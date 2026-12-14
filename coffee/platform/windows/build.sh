#!/usr/bin/env bash
# Assemble an unpacked Win64 SDK on Linux. No Wine needed.
set -euo pipefail
P=$(cd -- "$(dirname -- "$0")" && pwd)
R=$P/../..
J=$R/jit
C=$(command -v coffee2)
mkdir -p -- "${1:?usage: build.sh OUT}"
out=$(cd -- "$1" && pwd)
work=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
"$R/driver/tools/build-win64.sh" "$work"
"$J/tools/build-win64.sh" "$C" "$work"

cp "$P/"{README.md,smoke.cmd,tests/hello.cf} "$work/"
cp "$J/tests/win64/"{host.c,host.cfc,first.cf,second.cf,plugin.cf,coffee_host.cf} "$work/"
(
    cd "$work"
    build=( "$C" --target=x86_64-windows -j 1 --verify )
    for name in first second plugin hello; do
        "${build[@]}" "$name.cf" --emit-cir -o "$name.cir"
    done
    "${build[@]}" coffee_host.cf --emit-obj -o coffee_host.obj
    x86_64-w64-mingw32-gcc coffee_host.obj libcfjit.dll.a -Wl,--no-insert-timestamp -o coffee_host.exe
    x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 host.c -Wl,--no-insert-timestamp -o host.exe
)
mv "$work/"{*.exe,cfjit.dll,cfjit.h,cfjit.cfc,libcfjit.dll.a,host.c,host.cfc,*.cf,*.cir,README.md,smoke.cmd} "$out/"
