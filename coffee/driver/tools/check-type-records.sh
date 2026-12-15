#!/usr/bin/env bash
# Linux. Compare restored declaration signatures with uncached Coffee builds.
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
run=$(mktemp -d "$2/type-records.XXXXXXXX")
cd -- "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"
args=(entry.cf -I . --static --verify -j 1)

fail() {
    echo "FAIL $step: $* (see $run)" >&2
    exit 1
}

run_app() {
    local rc=0
    [[ -s $1 && -x $1 ]] || fail "missing executable $1"
    timeout -k 1 3 "$1" </dev/null >"$2" 2>&1 || rc=$?
    [[ $rc == "$3" ]] || fail "$1 exited $rc, expected $3"
}

# Keep the module command and paths fixed. Only the records-only replay
# has identical inputs to its predecessor and shares its full build.
check() {
    step=$1
    local want=$2 checked=$3 ref=${4:-$1} rc=0 stats
    local left="./shared.cf::Box<./shared.cf::Box<./left.cf::Item>>"
    local right="./shared.cf::Box<./shared.cf::Box<./right.cf::Item>>"
    mkdir "$step"
    touch -r stamp ./*.cf
    cp ./*.cf "$step/"
    if [[ $step == "$ref" ]]; then
        timeout -k 1 15 "$cc" "${args[@]}" -o "$step/full" </dev/null >"$step/full.log" 2>&1 || rc=$?
        if [[ $want == E100 ]]; then
            [[ $rc == 1 && ! -e $step/full ]] &&
                grep -Fxq 'entry.cf:5: type finding E100' "$step/full.log" &&
                grep -Fq "expected $left, found $right" "$step/full.log" ||
                fail "expected nominal type mismatch, full compiler exit $rc"
        else
            [[ $rc == 0 && ! -s $step/full.log ]] || fail "full compiler exit $rc"
            run_app "$step/full" "$step/full.out" "$want"
        fi
    fi

    rc=0
    timeout -k 1 15 "$cc" "${args[@]}" --modules modules --time -o app \
        </dev/null >"$step/modules.log" 2>&1 || rc=$?
    stats=$(grep '^signatures:' "$step/modules.log" || :)
    [[ $stats == "signatures: $checked checked, $((5 - checked)) restored" ]] ||
        fail "expected $checked checked out of 5, got '${stats:-no signature pass}' (exit $rc)"
    if [[ $want == E100 ]]; then
        [[ $rc == 1 ]] || fail "expected rejection, module compiler exit $rc"
        sed -n '/^front end: /,$p' "$step/modules.log" >"$step/modules.diag"
        diff -u "$step/full.log" "$step/modules.diag" || fail "diagnostics differ"
    else
        [[ $rc == 0 ]] || fail "module compiler exit $rc"
        cmp "$ref/full" app || fail "executable differs from full build"
        run_app ./app "$step/modules.out" "$want"
        cmp "$ref/full.out" "$step/modules.out" || fail "output differs"
    fi
    echo "ok $step ($want) $stats"
}

: >stamp
echo 'def base() -> int: return 1' >prefix.cf
cat >shared.cf <<'CF'
class Box<T>:
    value: T
def keep<T>(take x: T) -> T:
    return x
CF

# Same spelling and layout. Only the defining unit distinguishes the Items.
side() {
    cat >"$1.cf" <<CF
from shared import Box, keep
class Item:
    n: int
type Payload: Box<Box<Item>>
def make() -> Payload:
    return keep(Box(value=Box(value=Item(n=$2))))
def score(p: Payload) -> int:
    return p.value.value.n
CF
}

entry() {
    cat >entry.cf <<CF
from prefix import base
import left as a
import right as b
def main() -> int:
    return base() + a.score($1.make()) + b.score(b.make()) + $2
CF
}

side left 12
side right 31
entry a 0
check cold 44 5

# A no-op with the manifest would skip the front end. Supply only .cfti
# files to a new process, forcing it to regenerate every object.
step=records-only
mv app cold/app
mv modules cold/modules
mkdir modules
for unit in prefix shared left right entry; do
    files=(cold/modules/"${unit}"_*.cfti)
    [[ ${#files[@]} == 1 && -s ${files[0]} ]] || fail "expected one $unit record"
    cp -p "${files[0]}" modules/
done
check records-only 44 0 cold
grep -Fxq "incremental: 5 compiled, 0 reused" records-only/modules.log || fail "expected all five objects rebuilt"

# The first import adds symbols and interns types before both Payloads.
cat >>prefix.cf <<'CF'
class Noise:
    extra: int
type NoiseRef: &Noise
def spare(v: NoiseRef) -> int: return v.extra
CF
check shifted 44 1
grep -Fxq "typed bodies: 4 ranges restored, 1 recorded" shifted/modules.log || fail "expected four independently typed ranges"
for record in modules/{shared,left,right,entry}_*.cftb; do
    [[ -s "$record" ]] || fail "missing typed body record"
done
if cmp -s cold/modules/prefix_*.cfti modules/prefix_*.cfti; then fail "stale prefix record"; fi
for record in modules/{shared,left,right,entry}_*.cfti; do
    cmp "cold/$record" "$record" || fail "shift changed $record"
done

entry b 0
check wrong-type E100 1
cmp cold/modules/entry_*.cfti modules/entry_*.cfti || fail "rejection replaced the caller record"

# Break one hex digit of the seal, keeping the key, payload, size and mtime.
# Editing the caller forces the signature pass even with a live manifest.
step=repair
records=(modules/left_*.cfti)
record=${records[0]}
cmp "cold/$record" "$record" || fail "left record changed after shift"
size=$(stat -c %s "$record")
printf '!' | dd of="$record" bs=1 seek=$((size - 1)) conv=notrunc status=none
touch -r "cold/$record" "$record"
[[ $(stat -c %s "$record") == "$size" ]] && ! cmp -s "cold/$record" "$record" ||
    fail "expected same-size damage"
entry a 1
check repair 45 2
cmp "cold/$record" "$record" || fail "left record was not repaired byte for byte"
entry a 2
check repaired-hit 46 1
# Rebuild all objects with just the declaration and body records. One
# damaged body must not contaminate any of the four valid ranges.
mv modules repaired-hit/modules
mv app repaired-hit/app
mkdir modules
cp -p repaired-hit/modules/*.cft{b,i} modules/
record=(modules/left_*.cftb)
printf "!" | dd of="${record[0]}" bs=1 seek=34 conv=notrunc status=none
check body-repair 46 0 repaired-hit
grep -Fxq "typed bodies: 4 ranges restored, 1 recorded" body-repair/modules.log || fail "expected one local body repair"
cmp "repaired-hit/${record[0]}" "${record[0]}" || fail "typed body changed on repair"
echo 'PASS module type records'
