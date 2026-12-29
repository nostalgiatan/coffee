#!/usr/bin/env bash
# Exercise Darwin's mapping protocol with Coffee doubles, then run the same
# C host and Coffee fixtures against the native Linux core. An optional third
# argument tests build-profile.sh's single-coordinator object instead.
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

link=()
if [[ -n ${3-} ]]; then
    core=$3
    for name in first second; do
        source="$jit/tests/win64/$name.cf"
        if [[ $name == first ]]; then source="$here/probe.cf"; fi
        "$compiler" "$source" -I "$jit/tests/win64" --emit-lib=runtime -j 1 --verify -o "$out/$name.cflib"
    done
    first=$out/first.cflib
    second=$out/second.cflib
else
    target=$(uname -m)-linux
    "$here/build.sh" "$compiler" "$out" "$target"
    core=$out/cfjit.$target.o
    first=$out/first.$target.cflib
    second=$out/second.$target.cflib
    link=("$here/process_abi.c" -pthread -DCFJIT_THREADED "$jit/posix/jit_posix.c")
    cc -std=c11 -O2 -Wall -Wextra -Werror -pthread "$jit/tests/lazy_dispatch.c" -o "$out/schedule"
    "$out/schedule"
fi
# A Coffee definition of unlink would intercept a host's POSIX file cleanup.
nm -g --defined-only "$core" > "$out/exports"
if grep -Eq '[[:space:]]unlink$' "$out/exports"; then
    echo 'unexpected POSIX unlink definition in the embedded compiler' >&2
    exit 1
fi
cc -std=c11 -Wall -Wextra -Werror -I "$jit/include" "$here/host.c" "$here/io.c" \
    "${link[@]}" "$core" -o "$out/host"
"$out/host" "$first" "$second"
