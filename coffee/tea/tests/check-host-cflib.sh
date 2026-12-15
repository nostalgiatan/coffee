#!/usr/bin/env bash
# Run on Linux, macOS, Windows in Git Bash or Linux under Wine. Keep the
# matching compiler beside Tea and pass a writable scratch directory.
set -euo pipefail
if [[ $# != 2 ]]; then echo "usage: $0 TEA WORK" >&2; exit 2; fi
tools=$(cd -- "$(dirname -- "$1")" && pwd)
exe=$tools/$(basename -- "$1")
mkdir -p -- "$2"
scratch=$(mktemp -d "$2/tea-cflib.XXXXXXXX")
cd "$scratch"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD" PATH="$tools:$PATH"
echo "Tea portable library tests in $PWD"
runner=(env)
suffix=
if [[ $exe == *.exe ]]; then
    suffix=.exe
    if [[ $OSTYPE != msys* && $OSTYPE != cygwin* ]]; then
        runner=("${WINE:-wine}")
        export WINEPREFIX=${WINEPREFIX:-"$PWD/wine"} WINEDEBUG=-all
    fi
fi

expect() {
    local want=$1 code=0
    shift
    "${runner[@]}" "$@" >result.log 2>&1 || code=$?
    if [[ $code != "$want" ]]; then
        cat result.log >&2
        echo "expected $want, got $code for $*" >&2
        exit 1
    fi
}

mkdir -p provider/src client/src client/tests 'client/lib dir'
cd provider
expect 0 "$exe" --version
grep -Eq '^tea [0-9]+\.[0-9]+\.[0-9]+' result.log
expect 0 "$exe" help check
grep -Fq -- '--json' result.log
printf '[package]\nname = "scale"\n[build]\nmain = "src/exports.cf"\n' >coffee.toml
printf 'def main() -> int:\n    return True\n' >src/exports.cf
expect 1 "$exe" check --json -j 1
grep -Fq '"expected":"int","actual":"bool"' result.log
test "$(wc -l < result.log)" -eq 1
printf 'c def twice(x: int) -> int:\n    return x * 2\n' >src/exports.cf
expect 0 "$exe" lock
expect 0 "$exe" build --lib --locked -j 1
lib=target/build/scale.cflib
test "$(head -c 4 "$lib")" = CFL2
test ! -e "target/build/scale$suffix"
cp "$lib" '../client/lib dir/scale.cflib'
printf 'def broken(\n' >src/exports.cf
expect 1 "$exe" build --lib -j 1
cmp "$lib" '../client/lib dir/scale.cflib'
expect 2 "$exe" run --lib -j 1
expect 2 "$exe" check --lib -j 1

cd ../client
printf '[package]\nname = "client"\n[dependencies]\n' >coffee.toml
printf 'math = { path = "lib dir/scale.cflib", link = "static" }\n' >>coffee.toml
printf 'from scale import twice of c\n\ndef answer() -> int:\n    return twice(21)\n' >src/main.cf
expect 0 "$exe" deps
grep -Fx 'math -> lib dir/scale.cflib' result.log
expect 0 "$exe" lock
if command -v sha256sum >/dev/null; then
    hash=$(sha256sum 'lib dir/scale.cflib')
else
    hash=$(shasum -a 256 'lib dir/scale.cflib')
fi
grep -Fx "${hash%% *} cflib lib dir/scale.cflib" coffee.lock
expect 0 "$exe" lock --check
# Check declarations without requiring a main function or writing target.
printf 'c def twice(n: bool) -> bool:\n' >src/scale.cfc
expect 0 "$exe" check --locked -j 1
mv src/scale.cfc sidecar.txt
test ! -e target
printf '\ndef main() -> int:\n    return answer()\n' >>src/main.cf
printf 'from scale import twice of c\n\ndef main() -> int:\n    return twice(21) - 42\n' >tests/math.cf
expect 0 "$exe" build --locked -j 1
expect 42 "target/build/client$suffix"
expect 42 "$exe" run --locked -j 1
expect 0 "$exe" test --locked -j 1
test "$(cat target/test/math/status)" = 0
# The test program exits zero and emits nothing when used as a compiler.
(
    cd ../provider
    expect 1 "$exe" build --lib -j 1 --compiler "../client/target/test/math/bin$suffix"
    grep -F 'cannot publish' result.log
    cmp "$lib" '../client/lib dir/scale.cflib'
)
expect 1 "$exe" build --lib -j 1
test ! -e target/build/client.cflib
expect 1 "$exe" check -I 'lib dir/scale.cflib' -j 1
grep -F 'duplicate portable library' result.log

# A changed pin must block dispatch. An already linked client needs no file.
mv 'lib dir/scale.cflib' original
expect 42 "target/build/client$suffix"
printf 'CFL2\000bad' >'lib dir/scale.cflib'
expect 1 "$exe" lock --check
expect 1 "$exe" run --locked -j 1
grep -F 'stale coffee.lock' result.log
expect 1 "$exe" check -j 1
expect 1 "$exe" build -j 1
expect 42 "target/build/client$suffix"
mv original 'lib dir/scale.cflib'
sed 's/"static"/"shared"/' coffee.toml >shared.toml
mv shared.toml coffee.toml
if [[ $OSTYPE == linux* && -z $suffix ]]; then
    expect 0 "$exe" deps
    grep -Fx 'shared math -> lib dir/scale.cflib' result.log
    expect 0 "$exe" lock
    expect 0 "$exe" check --locked -j 1
    expect 42 "$exe" run --locked -j 1
    expect 0 "$exe" test --locked -j 1
else
    for cmd in deps lock check build run test; do
        expect 1 "$exe" "$cmd"
        grep -Fq 'shared .cflib' result.log
    done
fi
# A test-only input is also available to ordinary builds via explicit -I.
printf '[package]\nname = "client"\n[test-dependencies]\nmath = "lib dir/scale.cflib"\n' >coffee.toml
expect 0 "$exe" lock
expect 1 "$exe" check --locked -j 1
expect 0 "$exe" check --locked -j 1 -I 'lib dir/scale.cflib'
expect 42 "$exe" run --locked -j 1 -I 'lib dir/scale.cflib'
expect 0 "$exe" test --locked -j 1
# Repeat with the default binding, through a package-relative path.
mkdir -p helper/src
printf '[package]\nname = "helper"\n[dependencies]\nmath = "../lib dir/scale.cflib"\n' >helper/coffee.toml
printf '[package]\nname = "client"\n[dependencies]\nhelper = "helper"\n' >coffee.toml
expect 0 "$exe" lock
expect 42 "$exe" run --locked -j 1
expect 0 "$exe" check --locked -j 1
echo 'Tea portable library tests passed'
