#!/usr/bin/env bash
# Linux. Compare a live cross-module loan graph to cache-free controls.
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
run=$(mktemp -d "$PWD/loan-callgraph.XXXXXXXX")
export TMPDIR=$run TMP=$run TEMP=$run
echo "work=$run"
failures=0
fail() {
    echo "FAIL $mode/$step $*" >&2
    failures=$((failures + 1))
}

# Keep the signature and inline surface unchanged across origin edits.
leaf() {
    cat >"$1/value.cf" <<EOF
def pick(a: &int, b: &int) -> &int:
    let z = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1
    return $2
EOF
}

# The two 'choose' bindings have identical spellings but distinct providers.
# odd swaps its inputs, so right.b and left.a both denote the caller's x.
peer() {
    cat >pong.cf <<EOF
from ping import even
from $1.value import pick as choose
def odd(a: &int, b: &int, n: int) -> &int:
    if n == 0:
        return choose(b, a)
    return even(a, b, n - 1)
EOF
}

fixture() {
    mkdir left right
    leaf left a
    leaf right a
    peer right
    cat >ping.cf <<'EOF'
from pong import odd
from left.value import pick as choose
def even(a: &int, b: &int, n: int) -> &int:
    if n == 0:
        return choose(a, b)
    return odd(a, b, n - 1)
EOF
    relay
}

relay() {
    cat >relay.cf <<EOF
from ping import even
def relay${1:-}(a: &int, b: &int, n: int${2:-}) -> &int:
    return even(a, b, n)
EOF
}

writers() {
    cat >writer.cf <<'EOF'
def change(p: &mut int) -> void:
    *p = 31
EOF
    cat >forward.cf <<'EOF'
from writer import change
def forward(p: &mut int) -> void:
    change(p)
EOF
}

entry() {
    cat >entry.cf <<EOF
from relay import relay
from forward import forward
def main() -> int:
    let x = 7
    let y = 23
    let r = relay(&x, &y, $1)
    $2
    return *r + x + y
EOF
}

escape() {
    cat >entry.cf <<EOF
from relay import relay
def borrow(x: &int) -> &int:
    let y = 23
    return relay(x, &y, 3${1:-})
def main() -> int:
    let x = 7
    return *borrow(&x)
EOF
}

build() {
    local kind=$1 log=$step/$1.log rc=0
    timeout -k 1s 15s "$cc" entry.cf "${args[@]}" --static --verify --time -j 1 -o app \
        </dev/null >"$log" 2>&1 || rc=$?
    echo "$kind compiler=$rc" >>"$step/status"
    if [[ $want == E* ]]; then
        grep -E 'finding E[0-9]+|^  \|' "$log" >"$step/$kind.diag" || :
        if [[ $rc != 1 || $(grep -c "finding E" "$log") != 1 ]] || ! grep -Fxq "entry.cf:$line: ownership finding $want" "$log"; then
            fail "$kind expected $want at line $line, compiler=$rc"
        fi
        return
    fi
    if [[ $rc != 0 || ! -x app || ! -s cache/ownership ]]; then
        fail "$kind expected image and ownership, compiler=$rc"
        return
    fi
    timeout -k 1s 3s ./app </dev/null >"$step/$kind.out" 2>&1 || rc=$?
    echo "$kind app=$rc" >>"$step/status"
    [[ $rc == "$want" ]] || fail "$kind app=$rc expected $want"
    cp app "$step/$kind.app"
    cp cache/ownership "$step/$kind.ownership"
}

# Preserve identical command, cwd and inputs. A rejected image is never run.
check() {
    local step=$1 want=$2 line=${3:-0} file before=$failures
    mkdir "$step" "$step/live" "$step/cold"
    cp -R left right ./*.cf "$step/"
    build live
    for file in cache app; do
        if [[ -e $file ]]; then mv "$file" "$step/live/"; fi
    done
    build cold
    for file in cache app; do
        if [[ -e $file ]]; then mv "$file" "$step/cold/"; fi
        if [[ -e $step/live/$file ]]; then mv "$step/live/$file" .; fi
    done
    local products=(app out ownership)
    if [[ $want == E* ]]; then products=(diag); fi
    for file in "${products[@]}"; do
        cmp -s "$step/live.$file" "$step/cold.$file" || fail "$file mismatch"
    done
    if (( failures == before )); then echo "ok $mode/$step $want"; fi
}

for mode in modules incremental; do
    args=(--modules cache)
    if [[ $mode == incremental ]]; then args=(--incremental cache --function-units); fi
    mkdir "$run/$mode"
    cd "$run/$mode"
    fixture
    writers
    entry 3 'let noop = 0'
    check wide 53
    leaf right b
    check narrow 37
    entry 3 'forward(&mut y)'
    check mutate 45
    leaf right a
    check conflict E401 7
    leaf right b
    check recover 45
    entry 2 'forward(&mut y)'
    check even 45
    leaf left b
    check even_conflict E401 7
    leaf left a
    escape
    check safe 7
    leaf right a
    check escape E400 4
    check repeat E400 4
    leaf right b
    check restored 7
    peer left
    check rebind E400 4
    peer right
    check rebound 7

    # Flip both providers. The cycle now returns y on both branches.
    leaf left b
    leaf right a
    entry 3 'forward(&mut x)'
    check flipped 77
    entry 2 'forward(&mut x)'
    check flipped_even 77
    leaf right b
    check indirect_conflict E401 7

    # Rebuild the relay as a generic wrapper. The tag specializes the
    # wrapper without contributing to the result's loan set.
    leaf left a
    escape ", True"
    relay "<T>" ", tag: T"
    check generic 7
    leaf right a
    check generic_escape E400 4
    if ! grep -Eq '^ownership: .* [1-9][0-9]* reused' narrow/live.log; then
        echo "FAIL $mode no ownership reuse on narrow" >&2
        failures=$((failures + 1))
    fi
done
if (( failures )); then echo "FAIL $failures checks (see $run)" >&2; exit 1; fi
echo "PASS loan call graph"
