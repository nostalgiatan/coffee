#!/usr/bin/env bash
# Usage: bash build.sh DIR, where DIR contains coffee2, libcfjit.a and cfjit.h.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
dir=$(realpath "${1:?missing Coffee build directory}")
cc=("$dir/coffee2" "$src/work.cf" -j 1 -O3 --verify)
"${cc[@]}" --emit-obj --pic -o "$dir/work.o"
"${cc[@]}" --emit-lib=runtime -o "$dir/work.cflib"
"$dir/coffee2" "$src/../cold.cf" -j 1 -O1 --verify --emit-lib -o "$dir/profile-portable.cflib"
"$dir/coffee2" "$src/../cold.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$dir/profile-runtime.cflib"
flags=(-std=c11 -O3 -Wall -Wextra -Werror -fPIC)
clang "${flags[@]}" -c "$src/reference.c" -o "$dir/reference.o"
clang "${flags[@]}" -I "$dir" "$src/host.c" "$dir/reference.o" "$dir/work.o" \
    "$dir/libcfjit.a" -pthread -o "$dir/kernels"
