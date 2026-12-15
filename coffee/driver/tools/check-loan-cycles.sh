#!/usr/bin/env bash
# Linux. Check return-origin narrowing through a generic bridge and a cycle.
set -euo pipefail
unset CDPATH
export LC_ALL=C
ulimit -c 0
if [[ $# != 2 || -z ${1:-} || -z ${2:-} ]]; then
    echo "usage: $0 COMPILER SCRATCH" >&2
    exit 2
fi
cc=$1
if [[ $cc != */* && ! -f $cc ]]; then cc=$(command -v "$cc" || :); fi
[[ -f $cc && -x $cc ]] || { echo "not executable: $1" >&2; exit 2; }
[[ $cc == /* ]] || cc=$PWD/$cc
mkdir -p -- "$2"
cd -P -- "$2"
run=$(mktemp -d "$PWD/loan-cycles.XXXXXXXX")
export TMPDIR=$run TMP=$run TEMP=$run
echo "work=$run"

# Keep the provider, recursive peer and method above the inline threshold.
pad='let z = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1'

provider() {
    if [[ $kind == cycle ]]; then
        cat >left.cf <<EOF
from right import bounce
def pick(a: &int, b: &int) -> &int:
    $pad
    if *a == 0:
        return bounce(a, b)
EOF
    else
        cat >left.cf <<EOF
def pick(a: &int, b: &int) -> &int:
    $pad
EOF
    fi
    cat >>left.cf <<EOF
    if *a == 1:
        return $1
    return a
EOF
}

route() {
    local dependency call
    if [[ $kind == cycle ]]; then
        cat >right.cf <<EOF
from left import pick
def bounce(a: &int, b: &int) -> &int:
    $pad
    return pick(a, b)
EOF
        dependency='from left import pick'
        call='pick(a, b)'
    else
        cat >bridge.cf <<'EOF'
from left import pick
def bridge<T>(a: &int, b: &int, tag: T) -> &int:
    return pick(a, b)
EOF
        dependency='from bridge import bridge'
        call='bridge(a, b, self.tag)'
    fi
    cat >route.cf <<EOF
$dependency
class Route:
    tag: int
    def forward(self, a: &int, b: &int) -> &int:
        $pad
        return $call
EOF
}

entry() {
    cat >entry.cf <<EOF
from route import Route
def main() -> int:
    let r = Route(tag=1)
    let x = 7
    let y = 29
    let p = r.forward(&x, &y)
    $1
    return *p
EOF
}

# Keep running after a failed hot edit so the cold control and all four
# combinations still run. Never execute a previous image after a rejection.
failures=0
fail() {
    echo "FAIL $mode/$kind/$1 $2" >&2
    failures=$((failures + 1))
}

build() {
    local step=$1 rc=0
    mkdir "$step"
    cp entry.cf left.cf "$step/"
    timeout -k 1s 15s "$cc" entry.cf "${args[@]}" --static --verify -j 1 --time -o app \
        </dev/null >"$step/build.log" 2>&1 || rc=$?
    if (( rc != 0 )); then
        fail "$step" "compiler exit $rc (see $step/build.log)"
        grep -E 'finding E[0-9]+|^error:' "$step/build.log" >&2 || :
        return
    fi
    if [[ ! -s app || ! -x app || ! -s cache/ownership ]]; then
        fail "$step" "missing executable or ownership record"
        return
    fi
    timeout -k 1s 3s ./app </dev/null >"$step/out" 2>&1 || rc=$?
    if (( rc != 7 )); then
        fail "$step" "app exit $rc, expected 7"
        return
    fi
    cp app cache/ownership "$step/"
    echo "ok $mode/$kind/$step compiler=0 app=$rc"
}

compare() {
    local file
    # A missing image already failed in build.
    [[ -f $1/app && -f $2/app ]] || return 0
    for file in app out ownership; do
        cmp -s "$1/$file" "$2/$file" || fail "$1" "$file differs from $2"
    done
}

# The command line and cwd are part of the ownership key. Move both
# products aside so a fresh build sees identical arguments and no cache.
save_cache() {
    mkdir "$1"
    if [[ -d cache ]]; then mv cache "$1/"; fi
    if [[ -f app ]]; then mv app "$1/"; fi
}

for mode in modules incremental; do
    args=(--modules cache)
    if [[ $mode == incremental ]]; then args=(--incremental cache --function-units); fi
    for kind in pair cycle; do
        mkdir -p "$run/$mode/$kind"
        cd "$run/$mode/$kind"
        route
        provider b
        entry 'let noop = 0'
        build base

        # Pair edits both files together. The cycle must publish its
        # narrower summary before a later, entry-only edit consumes it.
        provider a
        if [[ $kind == cycle ]]; then build narrow; fi
        entry 'y = 11'
        build write
        save_cache live

        if [[ $kind == cycle ]]; then
            entry 'let noop = 0'
            build narrow_clean
            compare narrow narrow_clean
            entry 'y = 11'
            build control
            save_cache fresh
        fi
        build clean
        compare write clean
        if [[ $kind == cycle ]]; then compare control clean; fi
    done
done
if (( failures )); then
    echo "FAIL $failures checks (see $run)" >&2
    exit 1
fi
echo "PASS loan cycles (pair and cycle, modules and incremental function units)"
