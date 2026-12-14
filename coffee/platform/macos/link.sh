#!/bin/sh
# macOS with Command Line Tools. Link the current process architecture.
set -eu
cd "$(dirname "$0")"
case "$(uname -sm)" in
    'Darwin arm64') arch=arm64; cpu=aarch64 ;;
    'Darwin x86_64') arch=x86_64; cpu=x86_64 ;;
    *) echo "Run link.sh on an arm64 or x86_64 Mac" >&2; exit 2 ;;
esac
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
for tool in coffee2 cflsp; do
    cc -arch "$arch" -std=c11 -Wall -Wextra -Werror -O2 host.c "$tool-$cpu.o" \
        -Wl,-stack_size,0x2000000 -o "$tool"
done
