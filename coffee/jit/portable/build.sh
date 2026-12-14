#!/usr/bin/env bash
# Linux: build.sh COFFEE2 OUT [TARGET ...]. One object per native test host.
set -euo pipefail
cc=$(realpath "${1:?pass a Linux coffee2 executable}")
mkdir -p -- "${2:?pass an output directory}"
out=$(realpath "$2")
shift 2
if (( $# == 0 )); then
    set -- x86_64-macos aarch64-macos aarch64-windows
fi
here=$(cd -- "$(dirname -- "$0")" && pwd)
jit=$here/..
root=$jit/..
stage=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

# Imports beside their importer win over -I. Stage the IR importers as well
# as txt.cf and the three consumers of image_host. Leave the checkout intact.
cp "$root/ir/src/"*.cf "$stage/"
cp "$root/driver/src/files.cf" "$jit/src/"{embed_core,embed_config,embed_gate,loader}.cf "$stage/"
cp "$here/"{library.cf,portable_io.cfc} "$stage/"
cp "$here/host_io.cf" "$stage/"
inc=(-I "$stage" -I "$jit/src" -I "$root/ld/src" -I "$root/driver/src"
     -I "$root/own/src" -I "$root/types/src" -I "$root/sema/src"
     -I "$root/parser/src" -I "$root/lexer/src")

for target in "$@"; do
    case "$target" in
        x86_64-macos|aarch64-macos)
            cp "$here/macos/"{darwin.cfc,image_host.cf} "$stage/"
            machine=183
            if [[ $target == x86_64-* ]]; then machine=62; fi
            ;;
        aarch64-windows)
            # Reuse the Win32 allocation, protection and cache operations.
            # Replace only the x64 machine selector in the staged copy.
            win=$root/platform/windows
            cp "$win/kernel32.cfc" "$stage/"
            sed '/^def jit_host_machine()/,+1d' "$win/image_host.cf" > "$stage/image_host.cf"
            machine=183
            ;;
        *) echo "unsupported portable JIT target: $target" >&2; exit 2 ;;
    esac
    printf '\ndef jit_host_machine() -> int:\n    return %s\n' "$machine" >> "$stage/image_host.cf"
    "$cc" "$stage/library.cf" "${inc[@]}" --target="$target" -j 1 --verify --emit-obj \
        -o "$stage/cfjit.$target.o"
    mv "$stage/cfjit.$target.o" "$out/"
    for fixture in first second; do
        "$cc" "$jit/tests/win64/$fixture.cf" --target="$target" -j 1 --verify --emit-cir \
            -o "$out/$fixture.$target.cir"
    done
    echo "Built $out/cfjit.$target.o"
done
