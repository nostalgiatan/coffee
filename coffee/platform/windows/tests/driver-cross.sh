#!/usr/bin/env bash
# Linux, after bash coffee/platform/windows/builtin/build.sh OUT. No Wine required.
set -euo pipefail
if (( $# != 1 )); then echo "usage: $0 OUT" >&2; exit 2; fi
out=$(cd -- "$1" && pwd)
p=$(cd -- "$(dirname -- "$0")/.." && pwd)
root=$(cd -- "$p/../.." && pwd)
work=$(mktemp -d "$out/check.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
source "$root/platform/host-sources.sh"

# The built-in PE has no COFF symbol table. Inspect both input objects
# for static references and the linked image for imported DLLs.
x86_64-w64-mingw32-nm "$out/coffee2.obj" "$out/files.obj" > "$work/object"
grep -Eq ' T clock_gettime$' "$work/object" || { echo "compiler object lacks the Coffee clock" >&2; exit 1; }
grep -Eq ' U QueryPerformanceCounter$' "$work/object"
grep -Eq ' U QueryPerformanceFrequency$' "$work/object"
grep -Eq ' T cf_host_image$' "$work/object"
x86_64-w64-mingw32-objdump -p "$out/coffee2.exe" > "$work/image"
if grep -Eiq 'pthread' "$work/object" "$work/image"; then
    echo 'unexpected pthread symbols in coffee2.exe' >&2
    exit 1
fi
awk '/DLL Name:/ {print tolower($3)}' "$work/image" | LC_ALL=C sort > "$work/imports"
printf '%s\n' kernel32.dll msvcrt.dll shell32.dll | diff -u - "$work/imports"

# Exercise the shared module layout and fail before a missing adapter can
# fall back to the Linux file of the same name.
stage_host_ir "$work/ir" "$root/ir/src" "$p/arm64"
test -L "$work/ir/txt.cf"
test "$work/ir/txt.cf" -ef "$root/ir/src/txt.cf"
test "$work/ir/host_io.cf" -ef "$p/arm64/host_io.cf"
if stage_host_ir "$work/bad" "$root/ir/src" "$work/missing" 2>"$work/error"; then
    echo 'missing host adapter was accepted' >&2
    exit 1
fi
grep -Fq 'missing/host_io.cf' "$work/error"
test ! -L "$work/bad/host_io.cf"

# Redirect std.platform.clock in this Linux test only. Run the actual
# Windows conversion and driver timing code with Coffee stand-ins for QPC.
fixture="$work/std/src/platform/linux"
mkdir -p "$fixture"
stage_host_sources "$fixture" "$root/../library/std/src/platform/windows/"{clock.cf,kernel32.cfc}
coffee2 "$p/tests/test_driver_clock.cf" -I "$p" -I "$root/ir/src" -I "$root/lexer/src" \
    -I "$work" -j 1 --verify --no-cc -o "$work/test-clock"
"$work/test-clock"
awk '$1 ~ /^cfjit_/ {print $1}' "$root/jit/windows/cfjit.def" > "$work/exports.txt"
coffee2 "$p/tests/test_jit_imports.cf" -I "$root/ld/src" -I "$root/driver/src" \
    -I "$root/ir/src" -I "$root/lexer/src" -j 1 --verify --no-cc -o "$work/test-jit-imports"
(cd "$work" && ./test-jit-imports)
echo 'PASS Win64 compiler linkage, host module selection and clock checks'
