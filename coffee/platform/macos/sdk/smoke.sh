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
