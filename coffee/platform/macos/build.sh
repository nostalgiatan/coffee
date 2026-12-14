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
mkdir -p "$stage/std/src/platform/macos"
cp "$p/platform_files.cf" "$stage/std/src/platform/macos/files.cf"
src=$root/lsp/src
cp "$src/"{main,frontend}.cf "$stage/"
inc=(-I "$stage" -I "$p")
# Stage the fixed-arity file adapter next to the IR files that import it.
cp -R "$root/ir/src" "$stage/ir"
cp "$p/host_io.cf" "$stage/ir/"
inc+=(-I "$stage/ir")
for module in lsp tea driver ir ld own types sema parser lexer; do
    inc+=(-I "$root/$module/src")
done
mkdir "$stage/compiler"
cp "$root/driver/src/"{main,incr,scalar,wasm,wasm_module}.cf "$stage/compiler/"
cp "$p/driver_host.cf" "$stage/compiler/"
cpus=(x86_64 aarch64)
if [[ $# == 2 ]]; then cpus=("$2"); fi
for cpu in "${cpus[@]}"; do
    case "$cpu" in x86_64|aarch64) ;; *) exit 2 ;; esac
    coffee2 "$stage/main.cf" "${inc[@]}" -I "$root/../library" \
        --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/cflsp-$cpu.o"
    coffee2 "$stage/compiler/main.cf" "${inc[@]}" --target="$cpu-macos" -j 1 --verify --emit-obj -o "$stage/coffee2-$cpu.o"
done
cp "$p/host.c" "$p/link.sh" "$p/smoke.sh" "$stage"/{cflsp,coffee2}-*.o "$out/"
# For editor analysis: cflsp -I OUT/cflsp-include -I REPO/library
# Keep this read-only host adapter separate from the user's standard library.
overlay="$out/cflsp-include/std/src/platform/macos"
mkdir -p "$overlay"
cp "$stage/std/src/platform/macos/files.cf" "$p/mac_host.cfc" "$overlay/"
