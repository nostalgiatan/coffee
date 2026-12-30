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
# The driver defaults to a.o. Do not truncate it when it is also an input.
/bin/cp first.o a.o
expect 1 ./standalone a.o 'extra file.o' --emit-obj
/bin/ln a.o alias.o
expect 1 ./standalone ./alias.o 'extra file.o' --emit-obj
/usr/bin/cmp first.o a.o
/bin/ln -s first.o alias.out
expect 1 ./standalone first.o -o alias.out
/usr/bin/cmp first.o a.o
# Neither end of a FIFO has a peer. The linker must return without waiting.
PATH=/usr/bin:/bin mkfifo blocked.o
/bin/ln -s blocked.o pipe-link.o
expect 1 ./standalone blocked.o -o rejected
expect 1 ./standalone first.o --emit-obj -o pipe-link.o
test -p blocked.o
test ! -e rejected
/bin/ln -s first.o input-link.o
PATH='' ./standalone input-link.o -o through-link
expect 42 ./through-link
# Preserve valid output symlinks and truncate the previously longer file.
/bin/cp expected.o existing.o
printf 'tail' >> existing.o
/bin/ln -s existing.o output-link.o
PATH='' ./standalone first.o 'extra file.o' --emit-obj -o output-link.o
test -L output-link.o
/usr/bin/cmp expected.o existing.o
/bin/ln -s missing-output dangling.out
expect 1 ./standalone first.o -o dangling.out
test ! -e missing-output
PATH='' ./standalone first.o 'extra file.o' --emit-obj --time > times
/usr/bin/grep -Eq '^  cli +[0-9]+ ms$' times
/usr/bin/grep -Eq '^  link +[0-9]+ ms$' times
/usr/bin/cmp expected.o a.o
PATH='' ./standalone a.o --time=trace -o -result > trace
/usr/bin/awk -F '\t' '
    NF != 5 || $1 != "CFTRACE" || $2 != 1 || $3 != 0 || $4 !~ /^[0-9]+$/ { exit 1 }
    $5 != (NR == 1 ? "cli" : "link") { exit 1 }
    END { if (NR != 2) exit 1 }
' trace
expect 42 ./-result
PATH='' ./standalone a.o -o --time > quiet
test ! -s quiet
/usr/bin/cmp ./-result ./--time
PATH='' ./standalone --target="$target" a.o
/usr/bin/cmp ./-result a.out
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
