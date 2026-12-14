#!/usr/bin/env bash
# Build a Linux-hosted compiler, or the portable C embedding object.
set -euo pipefail
usage() {
    echo "usage: $0 COFFEE2 OUT {full|native|target CPU-linux|embedded}" >&2
    exit 2
}
(( $# == 3 || $# == 4 )) || usage
cc=$(realpath "$1")
case $(uname -s):$(uname -m) in
    Linux:x86_64|Linux:aarch64|Linux:riscv64) host=$(uname -m) ;;
    *) echo "unsupported profile host" >&2; exit 2 ;;
esac
cpu=$host
case "$3" in
    full|native|embedded) (( $# == 3 )) || usage ;;
    target)
        case "${4-}" in
            x86_64-linux|aarch64-linux|riscv64-linux) cpu=${4%-linux} ;;
            *) usage ;;
        esac ;;
    *) usage ;;
esac
mkdir -p -- "$2"
out=$(realpath "$2")
stage=$(mktemp -d "$out/profile.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
export TMPDIR="$stage" TMP="$stage" TEMP="$stage"
cd "$(dirname "$0")/../../.."
flags=(-j 1 --verify)
for p in driver ir ld own types sema parser lexer; do flags+=(-I "coffee/$p/src"); done
# Single-target compilers apply the CPU's explicit optimization defaults.
# Select the same host defaults when bootstrapping one from a full compiler.
if [[ $3 != full ]]; then
    flags+=("--features=coffee.single,coffee.$cpu" "--target=$host-linux")
fi
if [[ $3 == embedded ]]; then
    "$cc" coffee/jit/portable/library.cf -I coffee/jit/portable/posix -I coffee/jit/src \
        "${flags[@]}" --emit-obj --pic -o "$stage/cfjit.o"
    mv -- "$stage/cfjit.o" "$out/"
else
    "$cc" coffee/driver/src/main.cf "${flags[@]}" --static -o "$stage/coffee2"
    mv -- "$stage/coffee2" "$out/"
fi
