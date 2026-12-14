#!/usr/bin/env bash
# Linux Tea on PATH is the byte-for-byte reference. No SDK files are changed.
set -euo pipefail
kit=$(cd -- "${1:?usage: check-lock.sh SDK WORK [tea.exe]}" && pwd)
mkdir -p -- "${2:?usage: check-lock.sh SDK WORK [tea.exe]}"
work=$(mktemp -d "$2/tea-lock.XXXXXXXX")
exe=$(realpath -- "${3:-$kit/tea.exe}")
host=$(realpath -- "$(command -v tea)")
cd "$work"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
echo "Tea lock smoke in $PWD"
mkdir tools
cp -- "$exe" tools/tea.exe
cp -- "$kit/coffee2.exe" tools/coffee2.exe
exe="$PWD/tools/tea.exe"
mkdir '锁 项目'
cd '锁 项目'

expect() {
    local expected=$1 status=0
    shift
    wine "$exe" "$@" >out 2>err || status=$?
    if [[ $status != "$expected" ]]; then
        cat out err >&2
        echo "tea $* returned $status, expected $expected" >&2
        exit 1
    fi
}

stale() {
    expect 1 "$@"
    if [[ $1 == lsp ]]; then
        test ! -s out
        grep -q '^tea: stale coffee.lock at line ' err
    else
        grep -q '^tea: stale coffee.lock at line ' out
    fi
    cmp coffee.lock reference
}

# The transitive path intentionally contains .. and a space. Include binary
# bytes, hidden files and a directory prefix that sorts before a sibling.
mkdir -p src tests pkg/src 'core #1/src/a' dev/src
printf '[package]\nname = "app"\n[dependencies]\npkg = "pkg"\n[test-dependencies]\ndev = "dev"\n' >coffee.toml
printf '[package]\nname = "pkg"\n[dependencies]\ncore = {path = "../core #1", version = "^1.0.0"}\n' >pkg/coffee.toml
printf '[package]\r\nname = "core"\r\nversion = "1.2.0"\r\n' >'core #1/coffee.toml'
printf '[package]\nname = "dev"\n[dependencies]\ncore = "../core #1"\n' >dev/coffee.toml
printf 'from pkg import value\ndef main() -> int:\n    return value()\n' >src/main.cf
printf 'from core import answer\ndef value() -> int:\n    return answer()\n' >pkg/src/pkg.cf
printf 'def answer() -> int:\n    return 42\n' >'core #1/src/core.cf'
printf 'def expected() -> int:\n    return 42\n' >dev/src/dev.cf
printf 'from pkg import value\nfrom dev import expected\ndef main() -> int:\n    return value() - expected()\n' >tests/main.cf
printf '\000\032\377\r\n' >'core #1/src/a/nested.o'
touch 'core #1/src/a.a' 'core #1/src/.extra.cfc'
"$host" lock
mv coffee.lock reference
grep -Fq ' source pkg/../core #1/src/a/nested.o' reference
grep -Fq ' source dev/src/dev.cf' reference

expect 2 lock --locked
expect 1 lock --check
grep -q 'missing coffee.lock' out
expect 1 check --locked -j 1
test ! -e coffee.lock
expect 0 lock
cmp reference coffee.lock
expect 0 lock --check
"$host" lock --check
printf 'damaged\000lock' >coffee.lock
expect 1 lock --check
printf 'damaged\000lock' | cmp - coffee.lock
expect 0 lock
cmp coffee.lock reference
expect 0 check --locked -j 1
expect 0 build --locked -j 1
expect 42 run --locked -j 1
expect 0 test --locked -j 1
grep -Fx 'test result: ok. 1 passed; 0 failed' out
# A known exit status proves the server was launched without an editor.
expect 42 lsp --locked --test --server target/build/app.exe
cp src/main.cf original.cf
printf 'from dev import expected\ndef main() -> int:\n    return expected()\n' >src/main.cf
expect 0 lock --check
expect 1 check --locked -j 1
grep -Fq 'compiler exited' out
mv original.cf src/main.cf

printf 'def expected() -> int:\n    return 43\n' >dev/src/dev.cf
for cmd in check build run test; do
    stale "$cmd" --locked -j 1 --compiler absent.exe
done
stale lsp --locked --server absent.exe
printf 'def expected() -> int:\n    return 42\n' >dev/src/dev.cf
printf 'ignored\n' >pkg/src/notes.txt
expect 0 lock --check
touch 'core #1/src/a/extra.cf'
stale lock --check
mv 'core #1/src/a/extra.cf' extra.cf
mv 'core #1/src/a.a' saved.a
stale lock --check
mv saved.a 'core #1/src/a.a'
printf '\000\032\376\r\n' >'core #1/src/a/nested.o'
stale run --locked -j 1
expect 0 lock
"$host" lock --check
printf '\000\032\377\r\n' >'core #1/src/a/nested.o'
expect 0 lock
cmp coffee.lock reference

cp dev/coffee.toml saved.toml
printf '\n[dependencies.c_libraries]\nunsupported = "native"\n' >>dev/coffee.toml
expect 1 lock
grep -Fq 'native dependency unsupported is unsupported on Windows' out
expect 1 build --locked -j 1
cmp coffee.lock reference
mv saved.toml dev/coffee.toml

# Reject an unrepresentable path during scanning, then force publication
# failure via a multiply linked destination. Both must preserve the old lock.
touch 'dev/src/测试.cf'
expect 1 lock
cmp coffee.lock reference
mv 'dev/src/测试.cf' ignored.cf
ln coffee.lock another-link
printf '\n# manifest edit\n' >>pkg/coffee.toml
stale lock --check
expect 1 lock
grep -Fq 'cannot publish coffee.lock' out
cmp coffee.lock reference
cmp another-link reference
if compgen -G 'coffee.lock.tea-tmp-*' >/dev/null; then exit 1; fi

# Wine versions differ in junction support. A Unix symlink by itself
# does not guarantee that Win32 reports FILE_ATTRIBUTE_REPARSE_POINT.
unlink another-link
expect 0 lock
cp coffee.lock reference
if wine cmd /c 'mklink /J pkg\src\junction dev\src' >junction.log 2>&1 &&
   wine cmd /c 'dir /al /b pkg\src' 2>>junction.log | tr -d '\r' | grep -ix 'junction' >/dev/null; then
    expect 1 lock
    grep -Fq 'cannot lock source directory pkg/src' out
    expect 1 lock --check
    cmp coffee.lock reference
else
    echo 'SKIP junction check (Wine did not expose a reparse point)'
fi
echo 'Windows tea lock smoke passed'
