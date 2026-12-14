#!/usr/bin/env bash
# Use current coffee2 and cfjit on PATH. All products stay on the project disk.
set -euo pipefail
[[ $(uname -sm) == 'Linux x86_64' ]] || { echo 'requires Linux x86-64' >&2; exit 2; }
src=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd -- "$src/../../../.." && pwd)
mkdir -p "$root/target"
work=$(mktemp -d "$root/target/cflib-probe.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work" LC_ALL=C
compiler=$(realpath "$(command -v coffee2)")
jit=$(realpath "$(command -v cfjit)")
cd "$work"
mkdir obj archive shared
for dir in obj archive shared; do cp "$src/scale.cfc" "$dir/"; done
# Keep the declaration away from the client so that -I controls resolution.
cp "$src/client.cf" .
flags=(-j 1 --verify)
"$compiler" "$src/scale.cf" "${flags[@]}" -O0 --emit-obj --pic -o obj/scale.o
ar rcs archive/libscale.a obj/scale.o
cc -std=c11 -Wall -Wextra -Werror -fPIC -c "$src/adapter.c" -o adapter.o
cc -shared -Wl,-z,defs,-z,text,-Bsymbolic-functions,-soname,libscale.so \
   adapter.o obj/scale.o -o shared/libscale.so

check_client() {
    local mode=$1 rc=0
    shift
    "$compiler" client.cf "${flags[@]}" "$@" -o "$mode.app"
    env -u LD_LIBRARY_PATH "./$mode.app" || rc=$?
    [[ $rc == 42 ]] || { echo "$mode returned $rc" >&2; exit 1; }
    echo "PASS $mode returned $rc"
}
check_client object --static -I "$work/obj/scale.cfc"
check_client archive --static -I "$work/archive/scale.cfc"
check_client shared --no-cc -I "$work/shared"
readelf -d shared.app > dynamic.txt
grep -Fq 'Shared library: [libscale.so]' dynamic.txt
readelf -d archive.app > archive.txt
if grep -Fq 'NEEDED' archive.txt; then exit 1; fi

cc -std=c11 -Wall -Wextra -Werror "$src/host.c" adapter.o archive/libscale.a -ldl -o host
./host
"$compiler" "$src/scale.cf" "${flags[@]}" --emit-lib=runtime -o scale.cflib
"$jit" --worker --timeout-ms=2000 scale.cflib scale i64 result.txt 11
grep -Fxq 'i64 40' result.txt
echo 'PASS explicit CFL2 worker returned 40 for scale(11)'
