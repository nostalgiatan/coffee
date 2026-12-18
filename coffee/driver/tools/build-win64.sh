#!/usr/bin/env bash
# Linux host. Usage: build-win64.sh [COFFEE2] OUT
# Defaults to `coffee2` on PATH when only OUT is provided.
set -euo pipefail
if [[ $# == 1 ]]; then
    compiler=coffee2
    out_arg=$1
elif [[ $# == 2 ]]; then
    compiler=$1
    out_arg=$2
else
    echo "usage: $0 [COFFEE2] OUT" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
windows="$root/platform/windows"
mkdir -p -- "$out_arg"
out=$(cd -- "$out_arg" && pwd)
export TMPDIR="$out" TMP="$out" TEMP="$out"

source "$root/platform/host-sources.sh"
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
stage_host_driver "$stage" "$root/driver/src" "$windows"
includes=(-I "$windows" -I "$root/../library")
for module in driver ir ld own types sema parser lexer; do
    includes+=(-I "$root/$module/src")
done
"$compiler" "$stage/main.cf" "${includes[@]}" -j 1 --verify --target=x86_64-windows \
    --emit-obj -o "$out/coffee2.obj"

x86_64-w64-mingw32-gcc "$out/coffee2.obj" "$windows/host.c" \
    -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd \
    -Wl,--stack,33554432,--no-insert-timestamp -static -lshell32 \
    -o "$out/coffee2.exe"
