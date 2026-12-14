#!/usr/bin/env bash
# Linux host, coffee2 on PATH. Usage: build-win64.sh OUT
set -euo pipefail
if [[ $# != 1 ]]; then
    echo "usage: $0 OUT" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
windows="$root/platform/windows"
mkdir -p -- "$1"
out=$(cd -- "$1" && pwd)
export TMPDIR="$out" TMP="$out" TEMP="$out"

source "$root/platform/host-sources.sh"
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
stage_host_driver "$stage" "$root/driver/src" "$windows"
includes=(-I "$windows" -I "$root/../library")
for module in driver ir ld own types sema parser lexer; do
    includes+=(-I "$root/$module/src")
done
coffee2 "$stage/main.cf" "${includes[@]}" -j 1 --verify --target=x86_64-windows \
    --emit-obj -o "$out/coffee2.obj"

x86_64-w64-mingw32-gcc "$out/coffee2.obj" "$windows/host.c" \
    -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd \
    -Wl,--stack,33554432,--no-insert-timestamp -static -lshell32 \
    -o "$out/coffee2.exe"
