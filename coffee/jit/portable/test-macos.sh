#!/usr/bin/env bash
# test-macos.sh cfjit.TARGET.o first.cflib second.cflib
# Link an ordinary local executable without hardened runtime or entitlements.
set -euo pipefail
# The worker deliberately faults in a disposable process.
ulimit -c 0
if (( $# != 3 )); then
    echo "usage: $0 cfjit.TARGET.o first.cflib second.cflib" >&2
    exit 2
fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=$(cd -- "$(dirname -- "$1")" && pwd)
arch=$(lipo -archs "$1" | sed 's/[[:space:]]*$//')
case "$arch" in
    arm64|x86_64) ;;
    *) echo "expected a thin arm64 or x86_64 object" >&2; exit 2 ;;
esac
stage=$(mktemp -d "$out/test.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"
cc -arch "$arch" -std=c11 -pthread -DCFJIT_THREADED -Wall -Wextra -Werror -I "$here/../include" \
   "$here/host.c" "$here/io.c" "$here/../posix/jit_posix.c" "$1" -Wl,-stack_size,0x2000000 -o "$stage/host"
"$stage/host" "$2" "$3"
