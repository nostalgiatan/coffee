#!/usr/bin/env bash
# Assemble an unpacked Win64 SDK on Linux. No Wine needed.
set -euo pipefail
P=$(cd -- "$(dirname -- "$0")" && pwd)
R=$P/../..
J=$R/jit
C=$(realpath "$(command -v coffee2)")
mkdir -p -- "${1:?usage: build.sh OUT}"
out=$(cd -- "$1" && pwd)
work=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
bash "$P/builtin/build.sh" --sdk "$C" "$work"
"$P/tests/driver-cross.sh" "$work"
# Build the host cfld here. The bootstrap SDK may predate the COFF writer.
includes=()
for module in ld ir driver own types sema parser lexer rt; do
    includes+=(-I "$R/$module/src")
done
"$C" "$R/ld/src/main.cf" "${includes[@]}" --static --verify -j 1 -o "$work/cfld"
"$J/tools/build-win64.sh" "$C" "$work" "$work/cfld"
"$R/tea/tools/build-win64.sh" "$C" "$work"
"$R/lsp/tools/build-win64.sh" "$C" "$work"

cp "$P/"{README.md,README.zh-CN.md,smoke.cmd,tests/hello.cf} "$work/"
cp "$J/tests/win64/"{host.c,host.cfc,first.cf,second.cf,plugin.cf,coffee_host.cf} "$work/"
(
    cd "$work"
    build=( "$C" --target=x86_64-windows -j 1 --verify )
    for name in first second plugin hello; do
        "${build[@]}" "$name.cf" --emit-lib=runtime -o "$name.cflib"
        test -s "$name.cflib"
    done
    "${build[@]}" coffee_host.cf --no-cc -o coffee_host.exe
    "${build[@]}" "$R/tea/toolchain/main.cf" -I "$R/../library" \
        -I "$R/../library/std/src/platform/windows" --no-cc -o tea-toolchain.exe
    "${build[@]}" "$R/../apps/cfquery/src/main.cf" -I "$R/../library" --no-cc -o cfquery.exe
    "${build[@]}" "$R/../apps/cfserver/src/main.cf" -I "$R/../library" --no-cc -o cfserver.exe
    x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 host.c -Wl,--no-insert-timestamp -o host.exe
)
mkdir -p "$out/library/std/src"
version=$("$C" --version)
printf '%s\n' "${version#coffee2 }" > "$out/VERSION"
printf '%s\n' x86_64-windows > "$out/TARGET"
# Tea locks all sources under src, including inactive platform modules.
cp -R "$R/../library/std/src/." "$out/library/std/src/"
cp "$R/../library/std/coffee.toml" "$out/library/std/"
cp "$R/../LICENSE" "$R/../NOTICE" "$out/"
cp "$J/tests/win64/static_host.c" "$out/"
mv "$work/libcfjit-static.a" "$out/"
"$work/cfld" --implib cfjit.dll "$J/windows/cfjit.def" -o "$out/cfjit.lib"
bash "$J/tools/install-bindings.sh" "$out"
mv "$work/"{*.exe,cfjit.dll,cfjit.h,cfjit.cfc,libcfjit.dll.a,host.c,host.cfc,*.cf,*.cflib,README.md,README.zh-CN.md,smoke.cmd} "$out/"
