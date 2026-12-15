#!/usr/bin/env bash
# Native Linux, macOS or Windows (Git Bash). Leave fixtures for inspection.
set -euo pipefail
if [[ $# != 2 ]]; then echo "usage: $0 TEA WORK" >&2; exit 2; fi
tools=$(cd -- "$(dirname -- "$1")" && pwd)
exe=$tools/$(basename -- "$1")
mkdir -p -- "$2"
scratch=$(mktemp -d "$2/tea-fmt.XXXXXXXX")
cd "$scratch"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD" PATH="$tools:$PATH"
echo "Tea formatter tests in $PWD"

expect() {
    local want=$1 code=0
    shift
    "$exe" fmt "$@" >result.log 2>&1 || code=$?
    if [[ $code != "$want" ]]; then
        cat result.log >&2
        echo "expected $want, got $code for tea fmt $*" >&2
        exit 1
    fi
    # Compare the entire listing, allowing native separators and CRLF.
    tr -d '\r' <result.log | tr '\\' '/' >output
}

mkdir -p 'empty dir'
printf 'ignored\n' >'empty dir/readme.txt'
expect 1 --check
grep -F 'no .cf files found' output | grep -F src | grep -F tests
expect 1 --check 'empty dir'
grep -F 'no .cf files found in empty dir' output
expect 2 --check ''
grep -F 'usage: tea fmt' output

printf 'def main()->int:\n    return 0\n' >dirty
printf 'def main() -> int:\n    return 0\n' >clean
main='src/one sub/two/main.cf'
nested='src/one sub/vendor'
mkdir -p 'src/one sub/two' "$nested/src" tests outside
printf '[package]\nname = "vendor"\n' >"$nested/coffee.toml"
cp dirty "$main"
cp dirty tests/test.cf
cp dirty "$nested/src/vendor.cf"
cp dirty outside/foreign.cf
cp dirty src/ignored.txt
cp clean src/clean.cf

# Git Bash may copy instead of linking. Require real links for this case.
if [[ $OSTYPE == msys* || $OSTYPE == cygwin* ]]; then
    export MSYS="${MSYS:-} winsymlinks:nativestrict"
fi
if ln -s ../outside src/linked && [[ -L src/linked ]] &&
   ln -s ../outside/foreign.cf src/link.cf && [[ -L src/link.cf ]]; then
    echo 'Testing directory and file symlinks'
elif [[ $OSTYPE == msys* || $OSTYPE == cygwin* ]]; then
    echo 'SKIP symlinks: native link creation unavailable' >&2
    # Move any emulated copies out of the scan.
    for link in src/linked src/link.cf; do
        if [[ -e $link || -L $link ]]; then mv "$link" .; fi
    done
else
    exit 1
fi

expect 1 --check
printf '%s\n' "$main" tests/test.cf | LC_ALL=C sort >expected
LC_ALL=C sort output | diff -u expected -
cmp dirty "$main"
cmp dirty tests/test.cf
expect 1 --check 'src/one sub'
printf '%s\n' "$main" | diff -u - output
cmp dirty "$main"

# Validate all paths before making the first edit.
expect 1 src 'empty dir'
grep -F 'no .cf files found in empty dir' output
cmp dirty "$main"
expect 0 src
cmp clean "$main"
cmp dirty tests/test.cf
expect 0 --check src
test ! -s output
expect 0
cmp clean tests/test.cf
expect 0 --check
test ! -s output
cmp dirty "$nested/src/vendor.cf"
cmp dirty outside/foreign.cf
cmp dirty src/ignored.txt
cmp clean src/clean.cf
echo 'Tea formatter tests passed'
