#!/usr/bin/env bash
# Exercise Darwin's mapping protocol with Coffee doubles, then run the same
# C host and Coffee fixtures against the native Linux single-threaded core.
set -euo pipefail
# The worker deliberately faults in a disposable process.
ulimit -c 0
compiler=$(realpath "${1:?pass a Linux coffee2 executable}")
mkdir -p -- "${2:?pass an output directory}"
here=$(cd -- "$(dirname -- "$0")" && pwd)
jit=$here/..
root=$jit/..
out=$(mktemp -d "$(realpath "$2")/test.XXXXXXXX")
trap 'rm -rf -- "$out"' EXIT
export TMPDIR="$out" TMP="$out" TEMP="$out"

"$compiler" "$here/test_macos.cf" -I "$here/macos" -I "$root/ir/src" \
    --emit-obj -j 1 --verify -o "$out/test_macos.o"
cc "$out/test_macos.o" -Wl,--wrap=mmap,--wrap=munmap,--wrap=mprotect,--wrap=sys_icache_invalidate \
    -o "$out/test_macos"
"$out/test_macos"
echo "PASS Darwin image host (Linux doubles)"

if [[ -n ${3-} ]]; then
    cp -- "$3" "$out/core.o"
else
    "$compiler" "$here/library.cf" -I "$here/posix" -I "$jit/src" -I "$root/ld/src" -I "$root/driver/src" \
    -I "$root/ir/src" -I "$root/own/src" -I "$root/types/src" -I "$root/sema/src" \
    -I "$root/parser/src" -I "$root/lexer/src" --emit-obj --pic -j 1 --verify -o "$out/core.o"
fi
# A Coffee definition of unlink would intercept a host's POSIX file cleanup.
nm -g --defined-only "$out/core.o" > "$out/exports"
if grep -Eq '[[:space:]]unlink$' "$out/exports"; then
    echo 'unexpected POSIX unlink definition in the embedded compiler' >&2
    exit 1
fi
for name in first second; do
    source="$jit/tests/win64/$name.cf"
    if [[ $name == first ]]; then source="$here/probe.cf"; fi
    "$compiler" "$source" -I "$jit/tests/win64" --emit-lib=runtime -j 1 --verify -o "$out/$name.cflib"
done
cc -std=c11 -Wall -Wextra -Werror -I "$jit/include" "$here/host.c" "$here/io.c" \
    "$out/core.o" -o "$out/host"
"$out/host" "$out/first.cflib" "$out/second.cflib"
