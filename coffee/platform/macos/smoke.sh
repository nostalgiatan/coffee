#!/bin/sh
# After link.sh, exercise stdio framing and two front-end snapshots.
set -eux
cd "$(dirname "$0")"
export LC_ALL=C
printf 'def main() -> int:\n    return 6 * 7\n' > "first build.cf"
./coffee2 'first build.cf' --verify -j 1 -o 'first build'
rc=0
'./first build' || rc=$?
test "$rc" = 42
./coffee2 'first build.cf' --verify --no-cc -j 1 -o direct
cmp 'first build' direct
codesign --verify --verbose ./direct
rc=0
./direct || rc=$?
test "$rc" = 42
# getppid is a system function outside Coffee's direct binding table.
# The native default can use the SDK. A strict link must fail instead.
printf 'c def getppid() -> int(4)+:\n' > parent.cfc
cat > sdk.cf <<'EOF'
from parent import getppid of c
def main() -> int:
    if getppid() > 0: return 42
    return 1
EOF
./coffee2 sdk.cf --verify -j 1 -o 'sdk build'
rc=0
'./sdk build' || rc=$?
test "$rc" = 42
rc=0
./coffee2 sdk.cf --verify -j 1 --no-cc -o strict > strict.log 2>&1 || rc=$?
test "$rc" = 1
grep -F 'macho: unsupported import _getppid' strict.log
test ! -e strict
for temp in 'first build.'????????'.o' 'sdk build.'????????'.o' strict.????????.o; do
    if [ -e "$temp" ]; then
        echo "temporary object survived the link: $temp" >&2
        exit 1
    fi
done
./coffee2 'first build.cf' --emit-obj -o first.o
./coffee2 'first build.cf' -j 1 --emit-lib=runtime -o 'first build.cflib'
test -s first.o
test -s 'first build.cflib'
case "$(uname -m)" in
    arm64) cpu=aarch64 ;;
    x86_64) cpu=x86_64 ;;
    *) exit 1 ;;
esac
image="first build.runtime.$cpu-macos.cflib"
./coffee2 'first build.cf' -j 1 --emit-lib=runtime
cmp 'first build.cflib' "$image"
./coffee2 --check-lib "$image"
rc=0
./coffee2 --check-lib "$image" --target=x86_64-windows > mismatch.log 2>&1 || rc=$?
test "$rc" = 1
grep -F 'target mismatch' mismatch.log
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

# Build a portable library natively, then consume only its binary descriptor.
printf 'c def adjust(n: int) -> int: return n + 1\n' > host.cf
./coffee2 host.cf --emit-lib --verify -o host.cflib
printf 'from host import adjust of c\nlet counter: int = 40\ndef main() -> int:\n    counter += 1\n    return adjust(counter)\n' > counter.cf
./coffee2 counter.cf -I host.cflib --no-cc --verify -o counter
codesign --verify --verbose ./counter
rc=0
./counter || rc=$?
test "$rc" = 42
./coffee2 formatter.cf --emit-lib --verify -o formatter.cflib
./coffee2 owned.cf -I formatter.cflib --verify -o owned
rc=0
./owned || rc=$?
test "$rc" = 42
echo 'Portable input with direct globals and SDK-linked string cleanup passed'

mkdir -p project
root=$(cd project && pwd -P)
printf 'def value() -> int: return 1\n' > project/leaf.cf
reply=$({
    frame '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"workspaceFolders":[{"uri":"file://'"$root"'"}]}}'
    frame '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file://'"$root"'/app.cf","version":1,"text":"from leaf import value\ndef use() -> int: return value()\n"}}}'
    frame '{"jsonrpc":"2.0","id":2,"method":"textDocument/references","params":{"textDocument":{"uri":"file://'"$root"'/app.cf"},"position":{"line":0,"character":17},"context":{"includeDeclaration":true}}}'
    frame '{"jsonrpc":"2.0","id":3,"method":"shutdown","params":{}}'
    frame '{"jsonrpc":"2.0","method":"exit","params":{}}'
} | ./cflsp -I "$root")
case "$reply" in
    *'"id":2,"result":['*'/leaf.cf"'*'"id":3,"result":null'*) echo 'Unopened declaration indexed' ;;
    *) printf '%s\n' "$reply" >&2; exit 1 ;;
esac
