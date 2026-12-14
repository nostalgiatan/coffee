#!/bin/sh
# After link.sh, exercise stdio framing and two front-end snapshots.
set -eux
cd "$(dirname "$0")"
export LC_ALL=C
printf 'def main() -> int:\n    return 6 * 7\n' > "first build.cf"
./coffee2 'first build.cf' --verify -j 1 -o 'first build'
for temp in 'first build.'????????'.o'; do
    if [ -e "$temp" ]; then
        echo "temporary object survived the SDK link: $temp" >&2
        exit 1
    fi
done
rc=0
'./first build' || rc=$?
test "$rc" = 42
./coffee2 'first build.cf' --verify --no-cc -j 1 -o direct
codesign --verify --verbose ./direct
rc=0
./direct || rc=$?
test "$rc" = 42
./coffee2 'first build.cf' --emit-obj -o first.o
./coffee2 'first build.cf' -j 1 --emit-lib=runtime
test -s first.o
test -s 'first build.cflib'
echo 'coffee2 native compile and run passed'
set +x
frame() {
    printf 'Content-Length: %s\r\n\r\n%s' "${#1}" "$1"
}
reply=$({
    frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}'
    frame '{"jsonrpc":"2.0","method":"initialized","params":{}}'
    frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///coffee-smoke.cf","version":1,"languageId":"coffee","text":"def main() -> int:\n    return absent()\n"}}}'
    frame '{"jsonrpc":"2.0","method":"textDocument/didChange","params":{"textDocument":{"uri":"file:///coffee-smoke.cf","version":2},"contentChanges":[{"text":"def main() -> int:\n    return 42\n"}]}}'
    frame '{"jsonrpc":"2.0","id":2,"method":"shutdown","params":{}}'
    frame '{"jsonrpc":"2.0","method":"exit","params":{}}'
} | ./cflsp -I .)
case "$reply" in
    *'"name":"cflsp"'*'"version":1,"diagnostics":[{'*'E200'*'"version":2,"diagnostics":[]'*'"id":2,"result":null'*) echo 'cflsp smoke passed' ;;
    *) printf '%s\n' "$reply" >&2; exit 1 ;;
esac
