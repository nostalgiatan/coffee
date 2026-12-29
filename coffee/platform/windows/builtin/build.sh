#!/usr/bin/env bash
# Linux host. Match build.ps1's x64 object set and import allowlist.
set -euo pipefail
sdk=false
if [[ ${1:-} == --sdk ]]; then sdk=true; shift; fi
case $# in
    1) compiler=coffee2 ;;
    2) compiler=$1; shift ;;
    *) echo "usage: $0 [--sdk] [COFFEE2] OUT" >&2; exit 2 ;;
esac
compiler=$(realpath -- "$(command -v -- "$compiler")")
windows=$(cd -- "$(dirname -- "$0")/.." && pwd)
root=$(cd -- "$windows/../.." && pwd)
mkdir -p -- "$1"
out=$(cd -- "$1" && pwd)
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

source "$root/platform/host-sources.sh"
stage_host_driver "$stage" "$root/driver/src" "$windows/builtin"
stage_host_ir "$stage/ir" "$root/ir/src" "$windows/builtin"
includes=(-I "$stage/ir" -I "$windows/builtin" -I "$windows" -I "$root/../library"
          -I "$root/../library/std/src/platform/windows")
for module in driver ld own types sema parser lexer; do
    includes+=(-I "$root/$module/src")
done
flags=(-j 1 --verify --target=x86_64-windows --emit-obj)
PATH='' "$compiler" "$stage/main.cf" "${includes[@]}" "${flags[@]}" -o "$stage/coffee2.obj"
PATH='' "$compiler" "$windows/builtin/files_io.cf" "${includes[@]}" "${flags[@]}" -o "$stage/files.obj"
tools=(coffee2)
if $sdk; then tools+=(cfld cfprof); fi
for tool in "${tools[@]}"; do
    if [[ $tool != coffee2 ]]; then
        PATH='' "$compiler" "$windows/builtin/$tool.cf" -I "$root/prof/src" "${includes[@]}" "${flags[@]}" -o "$stage/$tool.obj"
    fi
    PATH='' "$compiler" --target=x86_64-windows --link-objects "$stage/$tool.obj" "$stage/files.obj" \
        --no-cc --import-lib=kernel32 --import-lib=shell32 -o "$stage/$tool.exe"
done
mv -- "$stage/"{coffee2.obj,files.obj} "$stage/"*.exe "$out/"
