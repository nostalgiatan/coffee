#!/usr/bin/env bash
# Linux. Compare each --modules edit with a fresh build of the same source paths.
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
run=$(mktemp -d "$2/semantic-artifacts.XXXXXXXX")
cd -- "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"

fail() {
    echo "FAIL $step/$mode $* (see $run/$step)" >&2
    exit 1
}

# Hold the hot command, output and modules directory fixed across processes.
# JSON omits build statistics, so compare the entire diagnostic stream.
check() {
    local step=$1 want=$2 mode dir app log diag rc
    mkdir "$step"
    touch -r stamp ./*.cf
    cp ./*.cf "$step/"
    for mode in clean hot; do
        dir=$step/modules
        app=$step/app
        if [[ $mode == hot ]]; then dir=modules; app=./app; fi
        log=$step/$mode.diag
        rc=0
        timeout -k 1 15 "$cc" entry.cf -I . --static --verify -j 1 --diagnostics=json \
            --modules "$dir" -o "$app" </dev/null >"$log" 2>&1 || rc=$?
        if [[ $want == E* ]]; then
            diag=$(<"$log")
            [[ $rc == 1 && $diag != *$'\n'* && $diag == *"\"code\":${want#E},"* &&
                $diag == *"$3\""* ]] ||
                fail "expected $want in $3, compiler exit $rc"
        else
            [[ $rc == 0 && ! -s $log && -x $app ]] || fail "expected success, compiler exit $rc"
            timeout -k 1 3 "$app" </dev/null >"$step/$mode.out" 2>&1 || rc=$?
            [[ $rc == "$want" ]] || fail "exit $rc, expected $want"
        fi
    done
    diff -u "$step"/{clean,hot}.diag || fail "diagnostics differ"
    if [[ $want != E* ]]; then
        cmp "$step"/{clean,hot}.out || fail "output differs"
    fi
    echo "ok $step ($want)"
}

: >stamp
echo 'def base() -> int: return 1' >prefix.cf
cat >shared.cf <<'CF'
class Box<T>:
    value: T
def keep<T>(take x: T) -> T:
    return x
CF

side() {
    cat >"$1.cf" <<CF
from shared import Box, keep
class Item:
    $2: int
    $3: int
type Payload: Box<Box<Item>>
def make() -> Payload:
    return keep(Box(value=Box(value=Item($2=$4, $3=$5))))
CF
}

# Keep loan carriers above the inline limit. Changing pick's result should
# invalidate an unchanged caller through relay without changing any header.
pad='let z = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1'
origin() {
    cat >origin.cf <<CF
from left import Payload
def pick(a: &Payload, b: &${2:-Payload}) -> &Payload:
    $pad
    return $1
CF
}

cat >relay.cf <<CF
from left import Payload
from origin import pick
def relay(a: &Payload, b: &Payload) -> &Payload:
    $pad
    return pick(a, b)
CF

caller() {
    cat >caller.cf <<CF
from left import Payload, make
from relay import relay
def expose(x: &Payload) -> &Payload:
    $pad
    let y = make()
    return relay($1)
CF
}

entry() {
    cat >entry.cf <<CF
from prefix import base
import left as a
import right as b
from caller import expose
def main() -> int:
    let x = a.make()
    let y = b.make()
    let p = expose(&$1)
    ${2:-}
    return base() + p.value.value.n + y.value.value.n
CF
}

side left n pad 12 88
side right n pad 31 90
origin a
caller 'x, &y'
entry x
check initial 44
check warm 44

# The first import shifts later type and symbol IDs. Even identical layouts
# must not make &Box<Box<right.Item>> interchangeable with its left peer.
cat >>prefix.cf <<'CF'
class Noise:
    extra: int
type NoiseRef: &Noise
def spare(v: NoiseRef) -> int: return v.extra
CF
check shifted 44
entry y
check homonym E100 entry.cf
entry x
check restored 44

# Only the producer changes. The entry reads the field directly.
side right pad n 90 37
check reordered 50
side right pad m 90 37
check missing-field E106 entry.cf
side right pad n 90 38
check repaired 51

# A signature edit invalidates relay. A body-only edit reaches expose.
origin a int
check signature E100 relay.cf
origin a
check signature-restored 51
origin b
check origin-escape E400 caller.cf
check repeat E400 caller.cf
caller '&y, x'
check caller-swap 51
caller 'x, &y'
check caller-escape E400 caller.cf
origin a
check origin-restored 51

entry x 'x.value.value.n = 33'
check borrowed-write E303 entry.cf
entry x 'y.value.value.n = 33'
check peer-write 46
cp initial/prefix.cf prefix.cf
check unshifted 46
echo 'PASS module semantic artifacts'
