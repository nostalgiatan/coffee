#!/usr/bin/env bash
# Linux host, coffee2 on PATH. Build only, then run the hosts on their target.
#   ./build.sh windows OUT    host_dll.exe (keep cf_embed.dll beside it), host_static.exe
#   ./build.sh linux OUT      host_so (keep libcf_embed.so beside it, x86-64)
# Each host prints "cf_embed ok" and exits 0 on success.
set -euo pipefail
if [[ $# != 2 || ( $1 != windows && $1 != linux ) ]]; then
    echo "usage: $0 windows|linux OUT" >&2
    exit 2
fi
src=$(cd -- "$(dirname -- "$0")" && pwd)
mkdir -p -- "$2"
cd -- "$2"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"

compile=(coffee2 "$src/cf_embed.cf" --emit-obj --verify -O2 -j 1)
host=(-std=c11 -Wall -Wextra -Werror -O2 "$src/host.c")
if [[ $1 == windows ]]; then
    "${compile[@]}" --target=x86_64-windows -o cf_embed.obj
    coffee2 "$src/standalone.cf" --verify -O2 -j 1 --target=x86_64-windows -o standalone.exe
    mingw=x86_64-w64-mingw32
    link=("$mingw-gcc" -Wl,--no-insert-timestamp)
    "${link[@]}" -shared cf_embed.obj "$src/cf_embed.def" \
        -Wl,--out-implib,libcf_embed.dll.a -o cf_embed.dll
    "$mingw-ar" rcsD libcf_embed.a cf_embed.obj

    # Link the same C object twice. Explicit archive names avoid -l search order.
    "$mingw-gcc" "${host[@]}" -c -o host.obj
    "${link[@]}" host.obj libcf_embed.dll.a -o host_dll.exe
    "${link[@]}" host.obj libcf_embed.a -o host_static.exe
else
    "${compile[@]}" --target=x86_64-linux --pic -o cf_embed.o
    cc -shared -Wl,-z,defs,-z,noexecstack,-soname,libcf_embed.so cf_embed.o -o libcf_embed.so
    cc "${host[@]}" ./libcf_embed.so -Wl,-rpath,'$ORIGIN' -o host_so
fi
