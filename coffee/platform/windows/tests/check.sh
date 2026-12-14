#!/usr/bin/env bash
# After building the SDK, verify the host adapters and compare the COFF
# emitted by Linux and Windows. Use a dedicated project-local Wine prefix.
set -euo pipefail
P=$(cd -- "$(dirname -- "$0")/.." && pwd)
R=$(cd -- "$P/../.." && pwd)
kit=$(cd -- "${1:?usage: check.sh SDK WORK}" && pwd)
mkdir -p -- "${2:?usage: check.sh SDK WORK}"
work=$(mktemp -d "$2/win64.XXXXXXXX")
cd "$work"
export TMPDIR="$PWD" TEMP="$PWD" TMP="$PWD"
export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
echo "Windows checks in $PWD"
x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -O2 \
    "$P/tests/host.c" "$P/host.c" -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd \
    -lshell32 -o host-test.exe
wine host-test.exe

# Mirror the driver build's module selection. Keep cross-build and Win64
# input paths identical after translating the Z: drive.
mkdir compiler "中文 目录"
cp "$R/driver/src/"{main,incr,scalar}.cf "$P/driver_host.cf" compiler/
inc=(-I "$P")
win=(-I "Z:$P")
for module in driver ir ld own types sema parser lexer; do
    inc+=(-I "$R/$module/src")
    win+=(-I "Z:$R/$module/src")
done
flags=(--verify -j 1 --emit-obj)
coffee2 compiler/main.cf "${inc[@]}" "${flags[@]}" --target=x86_64-windows -o linux.obj
wine "$kit/coffee2.exe" compiler/main.cf "${win[@]}" "${flags[@]}" -o win.obj
cmp linux.obj win.obj

cp "$R/ir/tools/winembed/cf_embed.cf" "中文 目录/"
cp "$R/ir/tools/winembed/standalone.cf" "中文 目录/入口 文件.cf"
wine "$kit/coffee2.exe" '中文 目录\入口 文件.cf' --emit-cir -o '中文 目录\结果.cir'
wine "$kit/cfjit.exe" '中文 目录\结果.cir' > out
grep -Fx 'Coffee on Win64: -17.25' out

expect_error() {
    local want=$1 pattern=$2 status=0
    shift 2
    wine "$@" > log 2>&1 || status=$?
    if [[ $status != "$want" ]] || ! grep -Fq -- "$pattern" log; then
        cat log
        echo "unexpected exit $status from $*" >&2
        exit 1
    fi
}
cp "$kit/hello.cf" hello.cf
printf 'def main() -> int:\n    return syscall(39)\n' > syscall.cf
coffee2 hello.cf --emit-cir -o linux.cir
expect_error 2 'code 5' "$kit/cfjit.exe" linux.cir
expect_error 1 'cf_syscall' "$kit/coffee2.exe" syscall.cf --emit-cir -o reject.cir
expect_error 1 'cannot write' "$kit/coffee2.exe" hello.cf --emit-obj -o missing/file.obj
expect_error 1 'linking is unsupported' "$kit/coffee2.exe" hello.cf -o reject.exe
expect_error 2 'incremental' "$kit/coffee2.exe" hello.cf --incremental cache --emit-obj -o reject.obj
expect_error 2 'only -j 1' "$kit/coffee2.exe" hello.cf --emit-obj -j 2 -o reject.obj
test ! -e reject.cir && test ! -e reject.exe && test ! -e reject.obj || exit 1
echo 'Win64 host and compiler checks passed'
