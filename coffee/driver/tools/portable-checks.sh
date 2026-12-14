#!/usr/bin/env bash
# Build the same caller and callee for each object target. Native hosts
# consume the uploaded objects. Only these independent checks need LLD.
set -euo pipefail
cc=$(realpath "${1:?pass a Linux coffee2 executable}")
mkdir -p "${2:?pass an output directory}"
out=$(realpath "$2")
export TMPDIR="$out" TMP="$out" TEMP="$out"
cd "$(dirname "$0")/../../.."
src=coffee/driver/tests/portable
for target in x86_64-macos aarch64-macos aarch64-windows \
              x86_64-freebsd aarch64-freebsd riscv64-freebsd \
              x86_64-none aarch64-none riscv64-none; do
    args=(--target="$target" -I library --emit-obj -j 1 --verify)
    for unit in score host; do
        "$cc" "$src/$unit.cf" "${args[@]}" -O0 -o "$out/$unit.$target.o"
    done
    pair=("$out/score.$target.o" "$out/host.$target.o")
    case "$target" in
        *-macos|*-freebsd)
            "$cc" library/std/tests/host/clock_env.cf "${args[@]}" -o "$out/check.$target.o"
            ;;
    esac
    case "$target" in
        *-macos)
            cpu=x86_64
            if [[ $target == aarch64-* ]]; then cpu=arm64; fi
            ld.lld -flavor darwin -arch "$cpu" -dylib -platform_version macos 11 11 \
                -o "$out/$target.dylib" "${pair[@]}"
            ;;
        aarch64-windows)
            ld.lld -flavor link /machine:arm64 /dll /noentry /export:score "/implib:$out/score.lib" "/out:$out/score.dll" "${pair[@]}"
            "$cc" "$src/check.cf" "${args[@]}" -o "$out/check.obj"
            ld.lld -flavor link /machine:arm64 /nodefaultlib /subsystem:console /entry:check_score "/out:$out/check.exe" "$out/check.obj" "$out/score.lib"
            ;;
        *)
            ld.lld -static -e score -o "$out/$target.elf" "${pair[@]}"
            ;;
    esac
    echo "PASS $target"
done
