#!/usr/bin/env bash
# Linux host with coffee2 and a MinGW-w64 cross compiler.
set -euo pipefail
if [[ $# != 2 && ( $# != 3 || ${3:-} != --test-recovery ) ]]; then
    echo "usage: $0 coffee2 OUT [--test-recovery]" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
tea="$root/tea"
mkdir -p -- "$2"
stage=$(mktemp -d "$2/build.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"

# Source-local imports take precedence over -I. Stage the consumers of
# the host-specific file and directory operations with the Windows modules.
cp "$tea/src/"{deps,cmd_fmt,cmd_pack,cmd_update,pack_deps}.cf "$tea/windows/"*.cf "$tea/windows/tea_win.cfc" "$stage/"
"$1" "$stage/main.cf" -I "$stage" -I "$root/platform/windows" -I "$tea/src" \
    -I "$root/driver/src" -I "$root/ir/src" -I "$root/lexer/src" -I "$root/../library/std/src" \
    -j 1 --verify --target=x86_64-windows --emit-obj -o "$stage/tea.obj"

link_tea() {
    local name=$1
    shift
    x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror "$stage/tea.obj" "$tea/windows/tea.c" "$@" \
        -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd \
        -Wl,--stack,33554432,--no-insert-timestamp -lshell32 -lcrypt32 -o "$stage/$name"
}

link_tea tea.exe
mv -- "$stage/tea.exe" "$2/tea.exe"
# Native CI only. Keep the interrupt hook out of the shipping executable.
if [[ ${3:-} == --test-recovery ]]; then
    link_tea tea-interrupt.exe "$tea/windows/tests/interrupt.c" -Wl,--wrap,tea_update_move
    mv -- "$stage/tea-interrupt.exe" "$2/tea-interrupt.exe"
fi
