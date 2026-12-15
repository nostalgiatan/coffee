#!/usr/bin/env bash
# Linux. Compare module loan workers with the whole-program ownership pass.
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
run=$(mktemp -d "$PWD/loan-workers.XXXXXXXX")
export TMPDIR=$run TMP=$run TEMP=$run
echo "work=$run"
cd "$run"

fail() {
    echo "FAIL $step/$label $* (see $run/$step)" >&2
    exit 1
}

# Change only the return origin, keeping pick above the inline threshold.
provider() {
    cat >source.cf <<EOF
def pick(a: &int, b: &int) -> &int:
    let z = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1
    return $1
EOF
}

cat >left.cf <<'EOF'
from right import odd
from source import pick
def even(a: &int, b: &int, n: int) -> &int:
    if n == 0:
        return pick(a, b)
    return odd(a, b, n - 1)
EOF
cat >right.cf <<'EOF'
from left import even
def odd(a: &int, b: &int, n: int) -> &int:
    if n == 0:
        return a
    return even(a, b, n - 1)
EOF
cat >bridge.cf <<'EOF'
from left import even
def bridge<T>(a: &int, b: &int, n: int, tag: T) -> &int:
    return even(a, b, n)
EOF
cat >route.cf <<'EOF'
from bridge import bridge
class Route:
    tag: int
    def forward(self, a: &int, b: &int, n: int) -> &int:
        return bridge(a, b, n, self.tag)
EOF
cat >writer.cf <<'EOF'
def change(p: &mut int) -> void:
    *p = 31
EOF

entry() {
    cat >entry.cf <<EOF
from route import Route
from writer import change
def main() -> int:
    let x = 7
    let y = 23
    let r = Route(tag=1)
    let p = r.forward(&x, &y, 2)
    $1
    return *p + x + y
EOF
}

# Require a real multi-wave solve on the initial graph and provider edits.
# An entry-only edit can legitimately have just one reporting unit.
timing() {
    local row pattern='^loan units: ([0-9]+) reporting, ([0-9]+) waves, ([0-9]+) workers$'
    row=$(grep '^loan units:' "$1" | tail -1) || fail "missing loan timing"
    [[ $row =~ $pattern ]] || fail "bad timing: $row"
    local units=${BASH_REMATCH[1]} waves=${BASH_REMATCH[2]} peak=${BASH_REMATCH[3]}
    (( units > 0 && waves > 0 && peak > 0 && peak <= jobs )) || fail "$row"
    case $step in
        wide|narrow|conflict|escape)
            (( units >= 3 && waves > 1 && peak == jobs )) || fail "$row"
            echo "$step/$label $row"
            ;;
    esac
    if [[ $step == narrow && $label != *.cold ]]; then
        grep -Eq '^ownership: .* [1-9][0-9]* reused,' "$1" || fail "no ownership reuse"
    fi
}

build() {
    local label=$1 jobs=$2 rc=0 log=$step/$1.log flag=--time
    local -a rows
    shift 2
    if [[ $step == origins ]]; then flag=--diagnostics=json; fi
    timeout -k 1s 15s "$cc" entry.cf "$@" --static --verify "$flag" -j "$jobs" -o app \
        </dev/null >"$log" 2>&1 || rc=$?
    echo "$label compiler=$rc" >>"$step/status"
    if [[ $label != full && $flag == --time ]]; then timing "$log"; fi
    if [[ $want == E* ]]; then
        [[ $rc == 1 && ! -e app ]] || fail "expected rejection $want, compiler=$rc"
        if [[ $step == origins ]]; then
            # A worker reports both the use and its original move site.
            # The caller's separate diagnostic must follow in source order.
            mapfile -t rows <"$log"
            [[ ${#rows[@]} == 2 &&
                ${rows[0]} == '{"file":"./writer.cf","line":6,"column":16,"category":"ownership","code":300,'*'"origin":{"file":"./writer.cf","line":5,"column":18}}' &&
                ${rows[1]} == '{"file":"entry.cf","line":8,"column":5,"category":"ownership","code":303,'*'"origin":null}' ]] ||
                fail "wrong diagnostics or move origin"
            cp "$log" "$step/$label.diag"
        else
            [[ $(grep -c 'finding E' "$log") == 1 ]] &&
                grep -Fxq "entry.cf:$line: ownership finding $want" "$log" ||
                fail "expected $want at entry.cf:$line"
            grep -E '^front end:|\.cf:[0-9]+: |^  (\||help:)' "$log" >"$step/$label.diag"
        fi
        if [[ $label != full ]]; then
            cmp "$step/full.diag" "$step/$label.diag" || fail "diagnostics differ"
        fi
        return
    fi
    [[ $rc == 0 && -x app && -s app ]] || fail "expected image, compiler=$rc"
    timeout -k 1s 3s ./app </dev/null >"$step/$label.out" 2>&1 || rc=$?
    echo "$label app=$rc" >>"$step/status"
    [[ $rc == "$want" ]] || fail "app=$rc expected $want"
    mv app "$step/$label.app"
    if [[ $label != full ]]; then
        cmp "$step/full.out" "$step/$label.out" || fail "output differs"
        [[ -s cache/ownership ]] || fail "missing ownership"
        if [[ $label != "$mode-1" ]]; then
            cmp "$step/$mode-1.app" "$step/$label.app" || fail "image differs from serial"
        fi
        if [[ $mode == incremental ]]; then
            # Only borrow adds an extra function in the entry module.
            case $step in
                safe|restored)
                    grep -Fxq "function units: 1 split from entry" "$log" || fail "missing split"
                    ;;
                *) cmp "$step/modules-1.app" "$step/$label.app" || fail "same-layout images differ" ;;
            esac
        fi
    fi
}

# Swap independent histories into the same cwd and paths. The ownership
# key includes argv, so compare the entire record with a cache-free build
# at the same -j. The image itself must also match across worker counts.
check() {
    local step=$1 want=$2 line=${3:-0} mode jobs label
    local -a args
    mkdir "$step"
    cp ./*.cf "$step/"
    build full 1
    for mode in modules incremental; do
        args=(--modules cache)
        if [[ $mode == incremental ]]; then args=(--incremental cache --function-units); fi
        for jobs in 1 3; do
            label=$mode-$jobs
            if [[ -d $label ]]; then mv "$label" cache; fi
            build "$label" "$jobs" "${args[@]}"
            mv cache "$label"
            if [[ $want != E* && $step != wide ]]; then
                build "$label.cold" "$jobs" "${args[@]}"
                cmp "$label/ownership" cache/ownership || fail "hot and cold ownership differ"
                mv cache "$step/$label.cache"
            fi
        done
    done
    echo "ok $step $want"
}

provider b
entry 'let noop = 0'
check wide 53
provider a
check narrow 37
entry 'change(&mut y)'
check mutate 45
provider b
check conflict E401 8
entry 'y = 51'
check write E303 8

# Split borrow from main under --function-units. The recursive call now
# returns a reference to the local y only after the provider edit.
cat >entry.cf <<'EOF'
from route import Route
from writer import change
def borrow(x: &int) -> &int:
    let y = 23
    let r = Route(tag=1)
    return r.forward(x, &y, 2)
def main() -> int:
    let x = 7
    return *borrow(&x)
EOF
provider a
check safe 7
provider b
check escape E400 6
provider a
check restored 7

# JSON conflicts with --time. Use a separate multi-error edit for origins.
entry 'y = 51'
provider b
cat >>writer.cf <<'EOF'
def lost() -> int:
    let s = "moved"
    let t = take s
    return len(s)
EOF
check origins E300+E303
echo "PASS loan workers (full, modules and incremental function units, -j 1/3)"
