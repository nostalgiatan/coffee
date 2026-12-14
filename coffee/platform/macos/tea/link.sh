#!/bin/sh
# Link on the destination Mac using Command Line Tools.
set -eu
cd "$(dirname "$0")"
case "$(uname -sm)" in
    'Darwin arm64') arch=arm64; cpu=aarch64 ;;
    'Darwin x86_64') arch=x86_64; cpu=x86_64 ;;
    *) echo "Run link.sh on an arm64 or x86_64 Mac" >&2; exit 2 ;;
esac
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
cc -arch "$arch" -std=c11 -Wall -Wextra -Werror tea_host.c "tea-$cpu.o" \
   -Wl,-stack_size,0x2000000 -o tea
