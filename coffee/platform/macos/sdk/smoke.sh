#!/bin/bash
# Run in a clean directory with just the extracted tools visible.
set -euo pipefail
sdk=$(cd "$(/usr/bin/dirname "$0")" && pwd)
work=$(/usr/bin/mktemp -d "${TMPDIR:-/tmp}/coffee-sdk.XXXXXXXX")
trap '/bin/rm -rf -- "$work"' EXIT
cd "$work"
export PATH="$sdk/bin"
export TMPDIR="$work" TMP="$work" TEMP="$work"
version=$(<"$sdk/VERSION")
target=$(<"$sdk/TARGET")
for tool in coffee2 tea cflsp cfjit cfld cfprof; do
    test "$("$tool" --version)" = "$tool $version"
done
test "$(cfjit --print-target)" = "$target"
tea doctor
printf 'def main() -> int:\n    return 42\n' > 'first build.cf'
expect() {
    local want=$1 rc=0
    shift
    "$@" || rc=$?
    if [[ $rc != "$want" ]]; then
        echo "expected $want, got $rc from $*" >&2
        exit 1
    fi
}
coffee2 'first build.cf' --verify -j 1 --no-cc -o direct
expect 42 ./direct
expect 42 cfprof -- ./direct
expect 127 cfprof -- ./missing
coffee2 'first build.cf' --verify -j 1 --emit-obj -o first.o
cfld first.o -o linked
expect 42 ./linked
# A copy outside the SDK must work without coffee2, VERSION or a shell.
/bin/cp "$sdk/bin/cfld" ./standalone
test "$(PATH='' ./standalone --version)" = "cfld $version"
printf 'c def extra() -> int: return 7\n' > extra.cf
coffee2 extra.cf --verify -j 1 --emit-obj -o 'extra file.o'
coffee2 --link-objects first.o 'extra file.o' --emit-obj -o expected.o
PATH='' ./standalone first.o 'extra file.o' --emit-obj
/usr/bin/cmp expected.o a.o
PATH='' ./standalone --target="$target" a.o
expect 42 ./a.out
other=x86_64-macos
if [[ $target == x86_64-macos ]]; then other=aarch64-macos; fi
expect 1 ./standalone --target="$other" first.o -o rejected
expect 1 ./standalone first.o first.o -o rejected
expect 1 ./standalone 'first build.cf' -o rejected
expect 2 ./standalone first.o -o rejected -o another
test ! -e another
# This import is available from the Apple SDK but outside the strict list.
printf 'c def getppid() -> int(4)+:\n' > parent.cfc
printf 'from parent import getppid of c\ndef main() -> int: return int(getppid())\n' > sdk.cf
coffee2 sdk.cf --verify -j 1 --emit-obj -o sdk.o
expect 1 ./standalone sdk.o -o rejected
test ! -e rejected
coffee2 'first build.cf' --verify -j 1 --emit-lib=runtime
image="first build.runtime.$target.cflib"
coffee2 --check-lib "$image"
expect 42 cfjit "$image"
coffee2 'first build.cf' --target=x86_64-windows --verify -j 1 --emit-lib=runtime -o foreign.cflib
expect 2 cfjit foreign.cflib
coffee2 "$sdk/examples/plugin.cf" --verify -j 1 --emit-lib=runtime -o plugin.cflib
test "$("$sdk/examples/host" plugin.cflib)" = 42
printf 'CFL2' > bad.cflib
expect 2 cfjit bad.cflib
expect 1 "$sdk/examples/host" bad.cflib
echo "Coffee $version on $target passed SDK checks"
