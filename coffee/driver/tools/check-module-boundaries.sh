#!/usr/bin/env bash
# Linux regression checks for split syntax and incremental import projections.
set -euo pipefail
unset CDPATH
export LC_ALL=C
ulimit -c 0
if [[ $# != 2 || $1 != /* || ! -f $1 || ! -x $1 || $2 != /* ]]; then
    echo "usage: ${0##*/} /absolute/COMPILER /absolute/SCRATCH-DIR" >&2
    exit 2
fi
cc=$1
root=$(cd -- "$(dirname -- "$0")/../../.." && pwd -P)
[[ -d $root/library ]] || { echo "missing $root/library" >&2; exit 2; }
mkdir -p -- "$2"
work=$(mktemp -d "$2/module-boundaries.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
echo "work=$work"

fail() {
    echo "FAIL $name/$step: $* (see $PWD/$step.log)" >&2
    exit 1
}

check() {
    local step=$1 want=$2 rc=0 log=$1.log
    shift 2
    timeout -k 1 15 "$cc" main.cf -I "$root/library" -j 1 --time "$@" -o app >"$log" 2>&1 ||
        fail "compiler exited $?; $(grep -m1 -E 'error|finding' "$log" || tail -1 "$log")"
    timeout -k 1 3 ./app || rc=$?
    [[ $rc == "$want" ]] || fail "expected exit $want, got $rc"
    if grep -Eq '^timing: retry|^incremental: .*retrying' "$log"; then
        fail "unexpected compiler retry"
    fi
    [[ $(grep -c '^module AST:' "$log") == 1 ]] &&
        grep -Eq '^module AST: [0-9]+ parsed, [0-9]+ reused, [0-9]+ context, 0 flat bytes$' "$log" ||
        fail "expected one module AST pass with 0 flat bytes"
    if [[ $step == edit || $step == body ]]; then
        grep -qx 'imports: replayed 3 units, 1 changed' "$log" ||
            fail "expected replay with only alpha changed"
        if [[ $step == body ]]; then
            grep -qx 'interfaces: 2 imports, 1 projected bodies' "$log" ||
                fail "unchanged bravo body was not projected"
        else
            grep -qx 'imports: refreshed declarations before parsing' "$log" ||
                fail "stale declaration projection was not rejected before parsing"
        fi
    fi
    echo "ok $name/$step (exit $rc)"
}

provider() {
    local i
    {
        printf 'def value() -> int:\n    let x = %s\n' "$2"
        for ((i=0; i<20; i++)); do echo '    x += 1'; done
        echo '    return x'
    } >"$1.cf"
}

run_case() {
    local name=$1
    mkdir "$work/$name"
    cd "$work/$name"
    : >empty.cf
    echo 'from a import *' >main.cf
    case $name in
        signature)
            echo 'def f(' >a.cf
            printf ') -> int:\n    return 19\ndef main() -> int:\n    return f()\n' >>main.cf
            check build 19 ;;
        decorator)
            printf 'def fail(e: Error) -> int:\n    return 91\n@catch(fail)\n' >a.cf
            printf 'def main() -> int:\n    return 20\n' >>main.cf
            check build 20 ;;
        async-empty)
            cat >a.cf <<'CF'
from std.tasks import Task, yield_now, Scheduler
async def work(mut t: Task) -> int:
    let n: int = t.value
    await yield_now()
from empty import *
    return n + 12
CF
            cat >>main.cf <<'CF'
from std.tasks import Scheduler
def fail(err: Error) -> int:
    return 99
@catch(fail)
def main() -> int:
    let s = Scheduler.new(1)
    let id = s.spawn(work, 30)
    s.run()
    return s.result(id)
CF
            check build 42 ;;
        sync-empty)
            printf 'def f() -> int:\n    let n = 10\nfrom empty import *\n    return n + 9\n' >a.cf
            printf 'def main() -> int:\n    return f()\n' >>main.cf
            check build 19 ;;
        provider-add)
            provider alpha 7
            provider bravo 2
            cat >main.cf <<'CF'
import alpha as a
import bravo as b
def bar() -> int: return 9
def main() -> int:
    return a.value() + b.value() + bar()
CF
            check cold 58 --static --modules cache --verify
            provider alpha 8
            check body 59 --static --modules cache --verify
            echo 'def extra() -> int: return 4' >>alpha.cf
            check edit 59 --static --modules cache --verify ;;
    esac
}

pids=()
for test in signature decorator async-empty sync-empty provider-add; do
    run_case "$test" &
    pids+=("$!")
done
status=0
for pid in "${pids[@]}"; do wait "$pid" || status=1; done
exit "$status"
