#!/usr/bin/env bash
# Usage: bare-x86_64.sh /path/to/coffee2 output-dir
# Requires GNU x86-64 binutils, timeout and qemu-system-x86_64 with PC firmware.
set -euo pipefail
cc=${1:?pass a coffee2 executable}
out=${2:?pass an output directory}
src=$(realpath "$(dirname "$0")/../tests/bare")
mkdir -p "$out"
# Never reuse an old object or serial transcript, even on a retry.
work=$(mktemp -d "$(realpath "$out")/bare.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"

"$cc" "$src/boot.cf" --target=x86_64-none --emit-obj -j 1 --verify -o "$work/boot.o"
as --64 "$src/start.S" -o "$work/start.o"
cd "$work"
ld -m elf_x86_64 -static -nostdlib -T "$src/image.ld" start.o boot.o -o coffee.bin

status=0
timeout -k 2s 15s qemu-system-x86_64 \
    -machine pc -accel tcg -cpu qemu64 -m 32M -smp 1 \
    -no-user-config -nodefaults -nic none -display none -monitor none -no-reboot \
    -serial file:serial.log -device isa-debug-exit,iobase=0xf4,iosize=4 \
    -kernel coffee.bin || status=$?

# isa-debug-exit reports (value << 1) | 1. A reset or timeout must fail.
if (( status != 85 )); then
    echo "x86_64-none: expected QEMU status 85, got $status (serial: $work/serial.log)" >&2
    exit 1
fi
printf 'CF42\n' | cmp - "$work/serial.log"
echo 'PASS x86_64-none (QEMU TCG, COM1 CF42, exit 85)'
