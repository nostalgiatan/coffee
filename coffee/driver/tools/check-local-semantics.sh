#!/usr/bin/env bash
# Linux. Compare source edits against an uncached whole-program build.
set -euo pipefail
unset CDPATH
export LC_ALL=C
ulimit -c 0
if [[ $# != 2 || $1 != /* || ! -f $1 || ! -x $1 || $2 != /* ]]; then
    echo "usage: ${0##*/} /absolute/COMPILER /absolute/SCRATCH-DIR" >&2
    exit 2
fi
cc=$1
mkdir -p -- "$2"
run=$(mktemp -d "$2/local-semantics.XXXXXXXX")
cd -- "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"
args=(entry.cf -I . --static --verify -j 1)

fail() {
    echo "FAIL $step: $* (see $run)" >&2
    exit 1
}

check() {
    step=$1
    local want=$2 mode exe rc
    local -a flags
    mkdir "$step"
    touch -r stamp ./*.cf
    cp ./*.cf "$step/"
    for mode in cold modules; do
        exe=$step/full
        flags=()
        if [[ $mode == modules ]]; then
            exe=./app
            flags=(--modules modules)
        fi
        rc=0
        timeout -k 1 15 "$cc" "${args[@]}" "${flags[@]}" -o "$exe" \
            </dev/null >"$step/$mode.log" 2>&1 || rc=$?
        if [[ $want == E* ]]; then
            [[ $rc == 1 ]] && grep -Fxq "$3: type finding $want" "$step/$mode.log" &&
                grep -Fxq "  note: $4" "$step/$mode.log" ||
                fail "$mode expected $want, compiler exit $rc"
        else
            [[ $rc == 0 && -x $exe ]] ||
                fail "$mode compiler exit $rc"
            rc=0
            timeout -k 1 3 "$exe" </dev/null >"$step/$mode.out" 2>&1 || rc=$?
            [[ $rc == "$want" ]] || fail "$mode app exit $rc, expected $want"
        fi
    done
    sed -E '/^incremental: [0-9]+ compiled, [0-9]+ reused$/d' "$step/modules.log" >"$step/modules.diag"
    diff -u "$step/cold.log" "$step/modules.diag" || fail "diagnostics differ"
    if [[ $want != E* ]]; then
        cmp "$step/full" app || fail "binary differs"
        cmp "$step/cold.out" "$step/modules.out" || fail "output differs"
    fi
    echo "ok $step ($want)"
}

: >stamp
side() {
    cat >"$1.cf" <<CF
class Item:
    n: int
    def score(self) -> int:
        return self.n + $2
def read(x: Item) -> int:
    return x.score()
CF
}

# The same function text resolves to different nominal types and methods.
relay() {
    cat >"$1.cf" <<CF
import $2 as pick
def compute() -> int:
    let x = pick.Item(n=3)
    return x.score() + pick.read(x)
CF
}

dependency() {
    cat >dep.cf <<CF
def value(n: $1) -> int:
    return $2
CF
}

side left 1
side right 4
relay first left
relay second right
dependency '&int' '*n'
cat >entry.cf <<'CF'
import first as a
import second as b
from dep import value
def main() -> int:
    let n = 5
    return a.compute() * 10 + b.compute() + value(n)
CF
check cold-start 99

# Retain only semantic inputs. Exercise receiver flags, wrapper child IDs
# and type writes while regenerating every object at the original paths.
step=body-replay
mkdir "$step"
mv modules app cold-start/
# Build with the exact same command line as the records-only replay.
module_build() {
    timeout -k 1 15 "$cc" "${args[@]}" --modules modules --time -o ./app </dev/null >"$step/$1" 2>&1
}
module_build first
grep -Fxq 'local AST: 6 ranges checked' "$step/first" || fail "missing local checks"
# The counter is cumulative across ranges. Importing every symbol for
# every body would make it exactly six times the producer row count.
awk '/^body symbols: / { if ($3 > 0 && $6 == 6 && $3 < 6 * $9) ok=1 } END {exit !ok}' "$step/first" ||
    fail "private declaration tables were not selected"
cmp cold-start/app app || fail "timed cold build differs"
mv modules app "$step/"
mkdir modules
cp -p "$step"/modules/*.cft{b,i} modules/
module_build log
grep -Fxq 'typed bodies: 6 ranges restored, 0 recorded' "$step/log" || fail "missed body replay"
grep -Fxq 'incremental: 6 compiled, 0 reused' "$step/log" || fail "skipped codegen"
grep -Eq '^body symbols: 0 imported across 0 scopes from [1-9][0-9]* rows$' "$step/log" ||
    fail "body replay imported private scopes"
cmp cold-start/app app || fail "replayed methods or borrows differ"

# Shift the later units' symbol and type indices without editing the relays.
cat >>left.cf <<'CF'
class Noise:
    k: int
def extra(x: Noise) -> int: return x.k
CF
check shifted 99

relay first right
check switch 159
relay second left
check swap 153

# Force code generation from unchanged sources, then change the callee
# signature repeatedly. The caller must lose and regain its implicit borrow.
step=missing-object
objects=(modules/entry_*.o)
[[ ${#objects[@]} == 1 && -s ${objects[0]} ]] || fail "expected entry object"
mv "${objects[0]}" saved.o
check missing-object 153
cmp saved.o "${objects[0]}" || fail "entry object not rebuilt identically"
# Repeat the eviction with no repair build before the dependency edit.
mv "${objects[0]}" missing-object/entry.o
dependency int 'n + 2'
check by-value 155
cat >dep.cf <<'CF'
def value(n: &mut int) -> int:
    *n = *n + 4
    return *n
CF
check mutable 157
dependency '&bool' '7'
check invalid-borrow E100 entry.cf:6 'expected &bool, found int'
dependency '&int' '*n + 3'
check borrow-again 156

# Preserve both imports and pass a same-layout Item to the wrong unit.
sed -i '1iimport right as other' second.cf
sed -i 's/pick.Item/other.Item/' second.cf
check wrong-unit E100 ./second.cf:5 'expected ./left.cf::Item, found ./right.cf::Item'
relay second left
side left 2
check method-edit 158

# A hook discovered while emitting drop glue can request another method.
# Change only its body. Both caller specializations must be invalidated.
cat >lease.cf <<'CF'
let trace = 0
class Probe:
    def __drop__(self):
        trace = trace * 10 + 2
class Lease<T>:
    value: T
    tag: int
    def label(self) -> int: return self.tag
    def __drop__(self):
        trace = trace * 10 + self.label()
CF
cat >entry.cf <<'CF'
from lease import Lease, Probe, trace
def main() -> int:
    let a = Lease(value=Probe(), tag=1)
    let b = Lease(value="text", tag=3)
    del a
    del b
    return trace
CF
check generic-drop 123
sed -i 's/+ self.label()/+ self.label() + 1/' lease.cf
check changed-drop 224
mv entry.cf lease.cf changed-drop/
"$cc" --link-modules modules --static --verify -j 1 -o linked
cmp app linked || fail 'link without templates differs'
echo 'PASS local semantics'
