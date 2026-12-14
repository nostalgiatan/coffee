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
cp "$here/"{library.cf,portable_io.cfc,portable_worker.cf,portable_worker.cfc} "$stage/"
cp "$here/host_io.cf" "$stage/"
inc=(-I "$stage" -I "$jit/src" -I "$root/ld/src" -I "$root/driver/src"
     -I "$root/own/src" -I "$root/types/src" -I "$root/sema/src"
     -I "$root/parser/src" -I "$root/lexer/src")

for target in "$@"; do
    case "$target" in
        x86_64-macos|aarch64-macos)
            cp "$here/posix/"{worker_host.cf,worker_posix.cfc} "$stage/"
            cp "$here/macos/"{darwin.cfc,image_host.cf} "$stage/"
            ;;
        aarch64-windows)
            win=$root/platform/windows
            cp "$here/windows/worker_host.cf" "$jit/windows/process.cfc" "$stage/"
            cp "$win/"{kernel32.cfc,image_host.cf} "$stage/"
            ;;
        *) echo "unsupported portable JIT target: $target" >&2; exit 2 ;;
    esac
    "$cc" "$stage/library.cf" "${inc[@]}" --target="$target" -j 1 --verify --emit-obj \
        -o "$stage/cfjit.$target.o"
    mv "$stage/cfjit.$target.o" "$out/"
    for fixture in first second; do
        source="$jit/tests/win64/$fixture.cf"
        if [[ $fixture == first ]]; then source="$here/probe.cf"; fi
        "$cc" "$source" -I "$jit/tests/win64" --target="$target" -j 1 --verify --emit-lib=runtime \
            -o "$out/$fixture.$target.cflib"
    done
    echo "Built $out/cfjit.$target.o"
done
