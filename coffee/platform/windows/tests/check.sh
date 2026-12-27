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
source "$P/../host-sources.sh"
stage_host_driver compiler "$R/driver/src" "$P"
inc=(-I "$P" -I "$R/../library")
win=(-I "Z:$P" -I "Z:$R/../library")
for module in driver ir ld own types sema parser lexer; do
    inc+=(-I "$R/$module/src")
    win+=(-I "Z:$R/$module/src")
done
flags=(--verify -j 1 --emit-obj)
coffee2 compiler/main.cf "${inc[@]}" "${flags[@]}" --target=x86_64-windows -o linux.obj
wine "$kit/coffee2.exe" compiler/main.cf "${win[@]}" "${flags[@]}" --time -o win.obj > win-time.log || { cat win-time.log; exit 1; }
# A full compiler build takes measurable time. Catch a clock stuck at zero.
grep -Eq '^[[:space:]]+object[[:space:]]+[1-9][0-9]* ms[[:space:]]*$' win-time.log || { cat win-time.log; exit 1; }
cmp linux.obj win.obj

cp "$R/ir/tools/winembed/cf_embed.cf" "中文 目录/"
cp "$R/ir/tools/winembed/standalone.cf" "中文 目录/入口 文件.cf"
wine "$kit/coffee2.exe" '中文 目录\入口 文件.cf' -j 1 --emit-lib=runtime -o '中文 目录\结果.cflib'
wine "$kit/cfjit.exe" '中文 目录\结果.cflib' > out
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
coffee2 hello.cf -j 1 --emit-lib=runtime -o linux.cflib
expect_error 2 'incompatible CFL2 runtime target (code 5)' "$kit/cfjit.exe" linux.cflib
expect_error 1 'cf_syscall' "$kit/coffee2.exe" syscall.cf -j 1 --emit-lib=runtime -o reject.cflib
expect_error 1 'cannot write' "$kit/coffee2.exe" hello.cf --emit-obj -o missing/file.obj
expect_error 1 'only links Win64' "$kit/coffee2.exe" hello.cf --target=x86_64-linux -o reject.exe
expect_error 2 'incremental' "$kit/coffee2.exe" hello.cf --incremental cache --emit-obj -o reject.obj
expect_error 2 'only -j 1' "$kit/coffee2.exe" hello.cf --emit-obj -j 2 -o reject.obj
test ! -e reject.cflib && test ! -e reject.exe && test ! -e reject.obj || exit 1

# Compare the linked bytes, including imports, with no external linker.
cp "$P/tests/win64_link.cf" linked.cf
coffee2 linked.cf --target=x86_64-windows --no-cc -o cross.exe
wine "$kit/coffee2.exe" linked.cf -o native.exe
cmp cross.exe native.exe
rc=0
wine native.exe > linked.out || rc=$?
test "$rc" = 73
grep -Fx 'win64 4294967338 -4294967338 2' < <(tr -d '\r' < linked.out)

# Exercise project commands and both ways an editor starts the server.
mkdir app
(
    cd app
    wine "$kit/tea.exe" init demo
    expect_error 1 'cannot create' "$kit/tea.exe" init demo
    printf 'def f()->int:  \r\n    return 42  \r\n' > 'src/格式 文件.cf'
    wine "$kit/tea.exe" fmt 'src/格式 文件.cf'
    wine "$kit/tea.exe" fmt --check 'src/格式 文件.cf'
    printf 'def f() -> int:\r\n    return 42\r\n' > expected
    cmp expected 'src/格式 文件.cf'
    wine "$kit/tea.exe" check
    wine "$kit/tea.exe" run > run.log
    grep -Fx 'Hello, Coffee!' < <(tr -d '\r' < run.log)
    frame() {
        printf 'Content-Length: %d\r\n\r\n%s' "$(printf %s "$1" | wc -c)" "$1"
    }
    # Keep the request URI independent of the absolute work directory.
    doc='{"uri":"file:///C:/coffee/%E6%B5%8B%20a.cf"}'
    {
        frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}'
        frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///C:/coffee/%E6%B5%8B%20a.cf","version":1,"text":"from main import greeting\r\n\r\ndef test() -> str:\r\n    return greeting()\r\n"}}}'
        frame '{"jsonrpc":"2.0","id":2,"method":"textDocument/definition","params":{"textDocument":'"$doc"',"position":{"line":3,"character":13}}}'
        frame '{"jsonrpc":"2.0","id":4,"method":"textDocument/completion","params":{"textDocument":'"$doc"',"position":{"line":3,"character":13}}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didChange","params":{"textDocument":{"uri":"file:///C:/coffee/%E6%B5%8B%20a.cf","version":2},"contentChanges":[{"text":"def test() -> int:\n    return missing()\n"}]}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didClose","params":{"textDocument":'"$doc"'}}'
        # A previously missing import is provided by an editor buffer,
        # then disappears. The unmodified importer must get all three reports.
        frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///C:/coffee/client.cf","version":1,"text":"from supplied import answer\ndef test() -> int:\n    return answer()\n"}}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///C:/coffee/supplied.cf","version":1,"text":"def answer() -> int:\n    return 42\n"}}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didClose","params":{"textDocument":{"uri":"file:///C:/coffee/supplied.cf"}}}'
        frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///C:/coffee/member.cf","version":1,"text":"class Widget:\n    width: int\ndef measure(item: Widget) -> int:\n    return item.width\n"}}}'
        frame '{"jsonrpc":"2.0","id":5,"method":"textDocument/completion","params":{"textDocument":{"uri":"file:///C:/coffee/member.cf"},"position":{"line":3,"character":18}}}'
        frame '{"jsonrpc":"2.0","id":3,"method":"shutdown"}'
        frame '{"jsonrpc":"2.0","method":"exit"}'
    } > requests
    wine "$kit/cflsp.exe" -I src < requests > direct
    wine "$kit/tea.exe" lsp < requests > project
    cmp direct project
    grep -qF 'src/main.cf' direct
    grep -qF '"completionProvider":{"triggerCharacters":["."]}' direct
    grep -qF '"id":4,"result":[{"label":"greeting"' direct
    grep -qF '"version":2,"diagnostics":[{"severity":1' direct
    client='"uri":"file:///C:/coffee/client.cf","version":1,"diagnostics":'
    test "$(grep -Fc "${client}[]" direct)" = 1
    test "$(grep -Fc "${client}[{" direct)" = 2
    grep -qF '"id":5,"result":[{"label":"width","kind":5' direct
    grep -qF '"id":3,"result":null' direct
)
mkdir worker
(
    cd worker
    cp "$kit/cfjit.exe" "$kit/host.cfc" "$R/jit/tests/win64/"worker_{test,plugin}.cf .
    wine "$kit/coffee2.exe" worker_plugin.cf -j 1 --emit-lib=runtime -o 'worker plugin.cflib'
    wine "$kit/coffee2.exe" worker_test.cf --no-cc -o worker_test.exe
    wine worker_test.exe
)
echo 'Win64 host and compiler checks passed'
