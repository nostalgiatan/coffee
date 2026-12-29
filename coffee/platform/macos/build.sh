#!/usr/bin/env bash
# Linux: build.sh OUT [x86_64|aarch64]. Copy OUT to a Mac and run link.sh.
set -euo pipefail
if (( $# > 2 )); then echo "usage: $0 OUT [x86_64|aarch64]" >&2; exit 2; fi
p=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$p/../.." && pwd)
mkdir -p -- "${1:?usage: build.sh OUT [x86_64|aarch64]}"
out=$(cd -- "$1" && pwd)
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"
src=$root/lsp/src
inc=(-I "$stage" -I "$p")
source "$root/platform/host-sources.sh"
stage_macos_files "$stage" "$p"
stage_host_sources "$stage" "$src/"{main,frontend}.cf
stage_host_ir "$stage/ir" "$root/ir/src" "$p"
inc+=(-I "$stage/ir")
for module in lsp tea driver ir ld own types sema parser lexer; do
    inc+=(-I "$root/$module/src")
done
mkdir "$stage/compiler"
stage_host_driver "$stage/compiler" "$root/driver/src" "$p"
cpus=(x86_64 aarch64)
if [[ $# == 2 ]]; then cpus=("$2"); fi
for cpu in "${cpus[@]}"; do
    case "$cpu" in x86_64|aarch64) ;; *) exit 2 ;; esac
    coffee2 "$stage/main.cf" "${inc[@]}" -I "$root/../library" \
        --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/cflsp-$cpu.o"
    coffee2 "$stage/compiler/main.cf" "${inc[@]}" --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/coffee2-$cpu.o"
    coffee2 "$root/tea/toolchain/main.cf" -I "$root/../library" -I "$root/../library/std/src/platform/macos" \
        --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/tea-toolchain-$cpu.o"
done
cp "$root/driver/tests/portable/"{formatter,owned}.cf "$out/"
cp "$p/host.c" "$p/link.sh" "$p/smoke.sh" "$stage"/{cflsp,coffee2,tea-toolchain}-*.o "$out/"
# For editor analysis: cflsp -I OUT/cflsp-include -I REPO/library
# Keep this read-only host adapter separate from the user's standard library.
overlay="$out/cflsp-include/std/src/platform/macos"
mkdir -p "$overlay"
cp -L "$stage/std/src/platform/macos/files.cf" "$p/mac_host.cfc" "$overlay/"
