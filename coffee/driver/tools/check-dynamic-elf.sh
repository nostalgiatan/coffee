#!/usr/bin/env bash
# Test-only guest C libraries. See ../tests/dynamic_elf/README.md.
set -euo pipefail
cd "$(dirname "$0")/../../.."
: "${COFFEE2:?}" "${GUEST_USR:?}" "${TMPDIR:?}"
export TMP="$TMPDIR" TEMP="$TMPDIR" LC_ALL=C
fixture=coffee/driver/tests/dynamic_elf
mkdir -p "$TMPDIR"

check_imports() {
    local dump=$1 sym
    shift
    for sym; do
        if ! grep -q "UND $sym$" "$dump" || [[ $(grep -c "$slot .* $sym + 0$" "$dump") != 1 ]]; then
            echo "$dump: expected an import of $sym with one $slot relocation" >&2
            exit 1
        fi
    done
}

"$COFFEE2" coffee/ld/tests/test_dyn_stubs.cf -I coffee/ld/src \
  -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src \
  --no-cc --verify -j 1 -o "$TMPDIR/test_dyn_stubs"
"$TMPDIR/test_dyn_stubs"
"$COFFEE2" "$fixture/data.cf" -I coffee/ld/kit -I coffee/ld/src \
  -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src \
  --no-cc --verify -j 1 -o "$TMPDIR/data-gen"

# Both guests and the generated declarations must use the same binary alone.
author=$(mktemp "$TMPDIR/author.XXXXXXXX.cf")
cp "$fixture/cf_owned.cf" "$author"
lib="$TMPDIR/cf_owned.cflib"
PATH=/nonexistent "$COFFEE2" "$author" --emit-lib --verify -j 1 -o "$lib"
rm "$author"
PATH=/nonexistent "$COFFEE2" -c "$lib" -j 1 -o "$TMPDIR/cf_owned.cfc"
printf '%s\n' 'c def longer(take p0: str, take p1: str) -> str:' \
  'c def count(take p0: str) -> int:' | cmp - "$TMPDIR/cf_owned.cfc"

for cpu in aarch64 riscv64; do
    guest="$GUEST_USR/$cpu-linux-gnu"
    out="$TMPDIR/$cpu"
    mkdir -p "$out"
    cp "$fixture/client.cf" "$fixture/cf_probe.cfc" "$TMPDIR/cf_owned.cfc" "$out/"
    PATH=/nonexistent "$COFFEE2" "$lib" --target="$cpu-linux" \
      --shared --verify -j 1 -o "$out/libcf_owned.so"
    PATH=/nonexistent "$COFFEE2" "$fixture/provider.cf" --target="$cpu-linux" \
      --shared --verify -j 1 -o "$out/libcf_probe.so"
    PATH=/nonexistent "$COFFEE2" "$out/client.cf" --target="$cpu-linux" \
      -I "$guest/lib" --no-cc --verify -j 1 -o "$out/client"
    "$TMPDIR/data-gen" "$guest/lib/libc.so.6" "$out/data"
    readelf -WrDs "$out/libcf_owned.so" > "$out/owned.txt"
    readelf -WrDs "$out/libcf_probe.so" > "$out/probe.txt"
    readelf -W -l -d -rDs "$out/client" > "$out/elf.txt"
    readelf -WrD "$out/data" > "$out/data.txt"
    for so in libc.so.6 libm.so.6 libcf_probe.so libcf_owned.so; do
        grep -F "Shared library: [$so]" "$out/elf.txt"
    done
    grep -F "Library runpath: [$out]" "$out/elf.txt"
    case "$cpu" in
        aarch64) interp=ld-linux-aarch64.so.1; slot=R_AARCH64_GLOB_DAT; copy=R_AARCH64_COPY ;;
        riscv64) interp=ld-linux-riscv64-lp64d.so.1; slot=R_RISCV_64; copy=R_RISCV_COPY ;;
    esac
    grep -F "interpreter: /lib/$interp]" "$out/elf.txt"
    check_imports "$out/elf.txt" __libc_start_main join longer count
    check_imports "$out/owned.txt" free
    check_imports "$out/probe.txt" malloc memcpy free
    grep "$copy .*environ" "$out/data.txt"
    test "$(grep -c "$copy " "$out/data.txt")" = 1
    rc=0
    env -u LD_LIBRARY_PATH COFFEE_PROBE=1 "qemu-$cpu" -L "$guest" \
      "$out/client" 7 > "$out/stdout" || rc=$?
    test "$rc" = 37
    printf 'coffee 7 10.0\n' | cmp - "$out/stdout"
    rc=0
    "qemu-$cpu" -L "$guest" "$out/data" || rc=$?
    test "$rc" = 42
    echo "$cpu passed"
done
