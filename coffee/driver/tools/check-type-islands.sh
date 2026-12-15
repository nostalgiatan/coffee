#!/usr/bin/env bash
# Linux, Bash coproc and coreutils. Usage: check-type-islands.sh COMPILER SCRATCH-DIR
set -euo pipefail
export LC_ALL=C
unset CDPATH
ulimit -c 0
if [[ $# != 2 || -z ${1:-} || -z ${2:-} ]]; then
    echo "usage: check-type-islands.sh COMPILER SCRATCH-DIR" >&2
    exit 2
fi
cc=$1
instances=$(cd "$(dirname "$0")/../tests/instance_units" && pwd -P)
if [[ $cc != */* && ! -f $cc ]]; then cc=$(command -v "$cc" || :); fi
[[ -f $cc && -x $cc ]] || { echo "not executable: $1" >&2; exit 2; }
[[ $cc == /* ]] || cc=$PWD/$cc
mkdir -p -- "$2"
cd -P -- "$2"
run=$(mktemp -d "$PWD/type-islands.XXXXXXXX")
cd "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"
"$cc" "$instances/main.cf" -I "$instances" --static --modules units -j 1 --verify -o instances
./instances
"$cc" --link-modules units --static --verify -j 1 -o linked
cmp instances linked
args=(entry.cf -I . --static --function-units -j 1 --verify --time)
step=startup
worker=
last=

fail() {
    echo "FAIL $step: $* (see $run)" >&2
    exit 1
}

cleanup() {
    if [[ -n $worker ]]; then
        kill -TERM "$worker" 2>/dev/null || :
        wait "$worker" 2>/dev/null || :
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

expect() {
    local byte rc=0
    IFS= read -r -d '' -n 1 -t 10 -u "$reader" byte || rc=$?
    if [[ $1 == EOF && $rc == 1 ]]; then return; fi
    [[ $rc == 0 && $byte == "$1" ]] ||
        fail "expected $1, got $(printf '%q' "$byte") (read status $rc, see session.err)"
}

# Select diagnostics, including totals, excerpts, columns and help. Phase
# times and reuse counters vary independently of the source diagnostics.
diagnostics() {
    awk '/^front end: .*errors|^.*\.cf:[0-9]+:|^(error|warning):|^  (\||help:|note:)/' "$1"
}

run_app() {
    local rc=0
    [[ -s $1 && -x $1 ]] || fail "missing executable $1"
    timeout -k 1s 3s "$1" </dev/null >"$2" 2>&1 || rc=$?
    [[ $rc == "$3" ]] || fail "$1 exited $rc, expected $3"
}

# Keep the live app and cache in place throughout. A new compiler process,
# private empty cache and separate output see the same input paths and bytes.
check() {
    step=$1
    local want=$2 rc=0
    mkdir "$step"
    touch -r stamp *.cf
    cp -p *.cf "$step/"
    timeout -k 1s 10s "$cc" "${args[@]}" --incremental "$step/cache" -o "$step/app" \
        </dev/null >"$step/clean.log" 2>&1 || rc=$?
    if [[ $want =~ ^[0-9]+$ ]]; then
        [[ $rc == 0 ]] || fail "clean compiler exited $rc (see $step/clean.log)"
        run_app "$step/app" "$step/clean.out" "$want"
    else
        diagnostics "$step/clean.log" >"$step/clean.diag"
        [[ $rc == 1 && ! -e $step/app ]] && grep -Fq "$want" "$step/clean.diag" ||
            fail "expected clean rejection '$want', got $rc (see $step/clean.log)"
    fi

    : >session.err
    printf B >&"$writer"
    expect "$rc"
    cp session.err "$step/session.log"
    diagnostics "$step/session.log" >"$step/session.diag"
    if (( rc == 0 )); then
        [[ ! -s $step/session.diag ]] || fail "unexpected diagnostic after success"
        cmp "$step/app" app || fail "executable differs from clean build"
        run_app ./app "$step/session.out" "$want"
        cmp "$step/clean.out" "$step/session.out" || fail "program output differs"
        cp cache/build.manifest "$step/manifest"
        last=$step
    else
        diff -u "$step/clean.diag" "$step/session.diag" || fail "diagnostics differ"
        [[ -x app ]] && cmp "$last/app" app || fail "rejection damaged last executable"
        cmp "$last/manifest" cache/build.manifest || fail "rejection changed manifest"
    fi
    if [[ $step == left-first || $step == right-first ]]; then
        grep -Eq '^modules: 1 parsed, 3 reused$' "$step/session.log" ||
            fail "expected reuse of unchanged modules"
    fi
    echo "ok $step ($want)"
}

: >stamp
cat >shared.cf <<'CF'
class Box<T>:
    value: T
def keep<T>(take x: T) -> T:
    return x
CF

# Same public spellings, distinct nominal arguments and field offsets.
side() {
    local name=$1 n=$2 depth=$3 pad='' init='' ty='Box<Item>' field='p.value.n'
    if [[ $name == right ]]; then
        pad=$'    pad: int\n'
        init='pad=99, '
    fi
    local expr="Box(value=Item(${init}n=$n))"
    if [[ $depth == nested ]]; then
        ty="Box<$ty>"
        expr="Box(value=$expr)"
        field=p.value.value.n
    fi
    cat >"$name.cf" <<CF
from shared import Box, keep
class Item:
${pad}    n: int
type Payload: $ty
def make() -> Payload:
    return keep($expr)
def score(p: Payload) -> int:
    return $field
CF
}

entry() {
    cat >entry.cf <<CF
import left as a
import right as b
def main() -> int:
    return a.score($1.make()) + b.score($2.make())
CF
}

side left 12 single
side right 31 single
entry a b
coproc SESSION { exec timeout -k 1s 90s "$cc" --session "${args[@]}" --incremental cache -o app 2>>session.err; }
worker=$!
writer=${SESSION[1]}
exec {reader}<&"${SESSION[0]}"
expect R
check cold 43
check warm 43
side left 14 single
check left-first 45
side right 36 single
check both-lr 50
side left 12 single
side right 31 single
check rollback 43
side right 36 single
check right-first 48
side left 14 single
check both-rl 50
cmp both-lr/app both-rl/app || fail "edit order changed executable"

entry b b
check wrong-left 'expected ./shared.cf::Box<./left.cf::Item>, found ./shared.cf::Box<./right.cf::Item>'
entry a a
check wrong-right 'expected ./shared.cf::Box<./right.cf::Item>, found ./shared.cf::Box<./left.cf::Item>'
entry a b
check repair 50
side left 14 nested
check nested-left 50
side right 36 nested
check nested-both 50
entry b b
check nested-error 'type finding E100'
entry a b
side left 12 single
check restore-left 48
side right 31 single
check restore-both 43
cmp cold/app restore-both/app || fail "rollback changed executable"
# Pin the caller to the original return type across a producer-only edit.
cat >entry.cf <<'CF'
from shared import Box as Wrap
from left import Item as Local, make, score
import right as b
def main() -> int:
    let x: Wrap<Local> = make()
    return score(x) + b.score(b.make())
CF
check pinned 43
side left 12 nested
check stale-caller "type finding E100"
side left 12 single
check signature-rollback 43
cmp pinned/app signature-rollback/app || fail "signature rollback changed executable"

printf Q >&"$writer"
expect EOF
wait "$worker" || fail "worker exited with an error"
worker=
exec {reader}<&-
echo 'PASS type islands, edit order, diagnostics and recovery'
