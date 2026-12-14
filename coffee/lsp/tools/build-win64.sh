#!/usr/bin/env bash
# Linux host: build-win64.sh coffee2 OUT
set -euo pipefail
if [[ $# != 2 ]]; then
    echo "usage: $0 coffee2 OUT" >&2
    exit 2
fi
compiler=$(command -v -- "$1")
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
platform="$root/platform/windows"
mkdir -p -- "$2"
out=$(cd -- "$2" && pwd)
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

# Imports beside the importer precede -I. Keep both consumers of lsp_host
# together so the Linux fork and std_files modules never enter this build.
cp "$root/lsp/src/"{main,frontend}.cf "$stage/"
inc=(-I "$root/lsp/windows" -I "$platform")
for module in lsp tea driver ir ld own types sema parser lexer; do
    inc+=(-I "$root/$module/src")
done
"$compiler" "$stage/main.cf" "${inc[@]}" -I "$root/../library" \
    --target=x86_64-windows -j 1 --verify --emit-obj -o "$stage/cflsp.obj"

# The Coffee write hook delegates normal output to the shared host wrapper.
x86_64-w64-mingw32-gcc -D__wrap_write=cf_lsp_write "$stage/cflsp.obj" "$platform/host.c" \
    -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd \
    -Wl,--stack,33554432,--no-insert-timestamp -static -lwinpthread -lshell32 \
    -o "$stage/cflsp.exe"
mv -- "$stage/cflsp.exe" "$out/"
