#!/usr/bin/env bash
# Cross-check the SDK by running a real Tea package and its tests in Wine.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/../../../.." && pwd)
kit=$(cd -- "${1:?usage: portable.sh SDK WORK}" && pwd)
mkdir -p -- "${2:?usage: portable.sh SDK WORK}"
work=$(mktemp -d "$2/portable.XXXXXXXX")
cd "$work"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"
export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
echo "Portable library checks in $PWD"
mkdir -p apps/cfquery library
cp -R "$kit/library/std" library/
cp -R "$root/apps/cfquery/"{coffee.toml,src,tests} apps/cfquery/
cp "$root/library/std/tests/"{test_process,test_env,test_encoding,test_time,test_args,test_net,test_net_async,test_http}.cf apps/cfquery/tests/
cd apps/cfquery
tea lock
wine "$kit/tea.exe" lock --check
wine "$kit/tea.exe" test --locked -j 1 > report || { cat report; exit 1; }
grep -Fx 'test result: ok. 9 passed; 0 failed' report
export COFFEE_FIXTURE="咖啡 $(printf '%0300d' 1)"
wine target/test/test_env/bin.exe COFFEE_FIXTURE "$COFFEE_FIXTURE"
wine "$kit/tea.exe" build --locked
coffee2 src/main.cf -I src -I ../../library/std/src --target=x86_64-windows --no-cc -j 1 -o cross.exe
cmp target/build/cfquery.exe cross.exe
cmp cross.exe "$kit/cfquery.exe"

printf '%s\r\n' '{"level":2}' '{"level":2.0}' '{"level":"2"}' > '咖啡 记录.jsonl'
wine cross.exe --input '咖啡 记录.jsonl' --field level --equals 2 --count > result
printf '2\n' | cmp - result
# The CRT must preserve byte 26 and avoid expanding LF to CRLF.
printf '\032\n{"level":2}\n' | wine cross.exe --field level --equals 2 --count > result 2> errors
printf '1\n' | cmp - result
grep -qF 'line 1:' errors
echo 'Win64 portable library checks passed'
