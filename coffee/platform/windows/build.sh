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
"$R/driver/tools/build-win64.sh" "$work"
"$J/tools/build-win64.sh" "$C" "$work"
"$R/tea/tools/build-win64.sh" "$C" "$work"
"$R/lsp/tools/build-win64.sh" "$C" "$work"

cp "$P/"{README.md,smoke.cmd,tests/hello.cf} "$work/"
cp "$J/tests/win64/"{host.c,host.cfc,first.cf,second.cf,plugin.cf,coffee_host.cf} "$work/"
(
    cd "$work"
    build=( "$C" --target=x86_64-windows -j 1 --verify )
    for name in first second plugin hello; do
        "${build[@]}" "$name.cf" --emit-cir -o "$name.cir"
    done
    "${build[@]}" coffee_host.cf --no-cc -o coffee_host.exe
    "${build[@]}" "$R/../apps/cfquery/src/main.cf" -I "$R/../library" --no-cc -o cfquery.exe
    x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 host.c -Wl,--no-insert-timestamp -o host.exe
)
mkdir -p "$out/library/std/src"
cp "$R/../library/std/src/"{std,sys,io,mem,strings,path,maps,numbers,json,json_decimal,sha256,encoding,time,fs,env,args,process}.cf "$out/library/std/src/"
mkdir -p "$out/library/std/src/platform/windows"
cp "$R/../library/std/src/platform/windows/"*.{cf,cfc} "$out/library/std/src/platform/windows/"
cp "$R/../library/std/coffee.toml" "$out/library/std/"
mv "$work/"{*.exe,cfjit.dll,cfjit.h,cfjit.cfc,libcfjit.dll.a,host.c,host.cfc,*.cf,*.cir,README.md,smoke.cmd} "$out/"
