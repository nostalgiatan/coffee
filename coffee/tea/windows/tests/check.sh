#!/usr/bin/env bash
# Standalone Wine smoke after the SDK build. Optionally test a separate tea.exe.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
kit=$(cd -- "${1:?usage: check.sh SDK WORK [tea.exe]}" && pwd)
mkdir -p -- "${2:?usage: check.sh SDK WORK [tea.exe]}"
work=$(mktemp -d "$2/tea-test.XXXXXXXX")
tea=$(realpath -- "${3:-$kit/tea.exe}")
cd "$work"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
echo "Tea test smoke in $PWD"
if [[ $# == 3 ]]; then
    mkdir tools
    cp -- "$tea" "$PWD/tools/tea.exe"
    cp -- "$kit/coffee2.exe" "$PWD/tools/coffee2.exe"
    tea="$PWD/tools/tea.exe"
fi
mkdir "中文 项目"
cd "中文 项目"

expect() {
    local expected=$1 status=0
    shift
    wine "$tea" test "$@" >report 2>&1 || status=$?
    if [[ $status != "$expected" ]]; then
        cat report
        echo "tea test $* returned $status, expected $expected" >&2
        exit 1
    fi
}

expect 1
mkdir -p tests/sub tests/folder.cf
touch tests/.hidden.cf tests/sub/nested.cf tests/ignore.cfc
expect 1
grep -Fx 'tea: no tests in tests/' report
expect 2 -j 2
expect 2 --compiler
wine "$tea" init demo
mkdir -p fixtures/src kit '额外 路径'
printf '\n[test]\ninclude = ["kit"]\n[test-dependencies]\nfixtures = "fixtures"\n' >>coffee.toml
printf '[package]\nname = "fixtures"\n' >fixtures/coffee.toml
printf 'def one() -> int:\n    return 1\n' >fixtures/src/fixture.cf
printf 'def two() -> int:\n    return 2\n' >kit/helper.cf
printf 'def three() -> int:\n    return 3\n' >'额外 路径/extra.cf'
cp "$here/test_workdir.cf" 'tests/工作 目录.cf'
expect 0 -I '额外 路径' -j 1
grep -Fx 'test result: ok. 2 passed; 0 failed' report
printf 'tests/test_main.cf\ntests/工作 目录.cf\n' | cmp - target/test/list
test -s 'target/test/工作 目录/bin.exe'
test -f 'target/test/工作 目录/compile.log'
test -f 'target/test/工作 目录/run.log'
test "$(cat 'target/test/工作 目录/status')" = 0

cp "$here/../../../platform/windows/tests/win64_link.cf" tests/fail.cf
printf 'def main() -> int:\n    return missing()\n' >tests/broken.cf
expect 1 --compiler "Z:$kit/coffee2.exe" tests/fail.cf tests/broken.cf 'tests\test_main.cf'
grep -Fx 'test result: FAILED. 1 passed; 2 failed' report
printf 'tests/fail.cf\ntests/broken.cf\ntests/test_main.cf\n' | cmp - target/test/list
test "$(cat target/test/fail/status)" = 73
grep -F 'win64 4294967338 -4294967338 2' target/test/fail/run.log
test "$(cat target/test/broken/status)" = compile
test -s target/test/broken/compile.log
# An exit-zero compiler that emits nothing must never rerun the old binary.
expect 1 --compiler target/test/test_main/bin.exe 'tests/工作 目录.cf'
test ! -e 'target/test/工作 目录/bin.exe'
test "$(cat 'target/test/工作 目录/status')" = compile
expect 1 tests/../tests/test_main.cf
cp tests/test_main.cf tests/...cf
expect 1 tests/...cf
expect 1 tests/test_main.cf tests/TEST_MAIN.cf
cp tests/test_main.cf tests/LIST.cf
expect 1 tests/LIST.cf
test ! -e target/test/list
TEA_SERIAL_CACHE=1 sh "$here/../../tests/check-json.sh" wine "$tea"
echo 'Windows tea test smoke passed'
