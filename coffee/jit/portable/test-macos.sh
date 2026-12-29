#!/usr/bin/env bash
# test-macos.sh cfjit.TARGET.o first.cflib second.cflib [jit_posix.c]
# Link an ordinary local executable without hardened runtime or entitlements.
set -euo pipefail
# The worker deliberately faults in a disposable process.
ulimit -c 0
if (( $# != 3 && $# != 4 )); then
    echo "usage: $0 cfjit.TARGET.o first.cflib second.cflib [jit_posix.c]" >&2
    exit 2
fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
# A/B builds must pair the object with its own gate. Older objects
# define the public scope scalars that now live in the native gate.
gate=${4:-"$here/../posix/jit_posix.c"}
out=$(cd -- "$(dirname -- "$1")" && pwd)
arch=$(lipo -archs "$1" | sed 's/[[:space:]]*$//')
case "$arch" in
    arm64|x86_64) ;;
    *) echo "expected a thin arm64 or x86_64 object" >&2; exit 2 ;;
esac
stage=$(mktemp -d "$out/test.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"
# The A/B harness can also supply an object predating the lazy callback.
flags=(-DCFJIT_THREADED)
nm -g "$1" > "$stage/symbols"
if ! grep -q ' _cfjit_materialize$' "$stage/symbols"; then flags+=(-DCFJIT_LEGACY_OBJECT); fi
# A/B also links older objects that relied on the C adapter for all 14
# entries. Always require the complete ABI in the normal three-argument test.
if (( $# == 4 )) && ! grep -Eq ' _cfjit_(cancel_all|submit_void|call_i64_isolated)$' "$stage/symbols"; then
    flags+=(-DCFJIT_LEGACY_PROCESS_ABI)
elif (( $# == 4 )) && ! grep -Eq ' _cfjit_run(_i64v_isolated|_i64v_worker|_void_worker)?$' "$stage/symbols"; then
    # Transitional baselines provided ten narrow entries in Coffee.
    flags+=(-DCFJIT_LEGACY_NARROW_PROCESS_ABI)
fi
cc -arch "$arch" -std=c11 -O2 -Wall -Wextra -Werror -pthread "$here/../tests/lazy_dispatch.c" -o "$stage/schedule"
"$stage/schedule"
cc -arch "$arch" -std=c11 -pthread "${flags[@]}" -Wall -Wextra -Werror -I "$here/../include" \
   "$here/host.c" "$here/io.c" "$gate" "$1" -Wl,-stack_size,0x2000000 -o "$stage/host"
"$stage/host" "$2" "$3"
