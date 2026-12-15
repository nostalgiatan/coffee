#!/usr/bin/env bash
# Recompile the real driver with only its entry file in the input tree.
set -euo pipefail
cc=${1:?pass an absolute path to coffee2}
test "${cc:0:1}" = /
mkdir -p "${2:?pass a private work directory}"
dir=$(cd "$2" && pwd -P)
export TMPDIR="$dir" TMP="$dir" TEMP="$dir"
work=$(mktemp -d "$dir/entry.XXXXXXXX")
cd "$(dirname "$0")/../../.."
args=()
for pkg in driver ir ld own types sema parser lexer; do
    mkdir -p "$work/coffee/$pkg"
    cp -R "coffee/$pkg/src" "$work/coffee/$pkg/src"
    args+=(-I "coffee/$pkg/src")
done
cd "$work"
entry=coffee/driver/src/main.cf
cp "$entry" orig
sed '/^def usage()/,/^def main()/s/^    return 2$/    return 3/' orig >edit
if cmp -s orig edit; then echo 'Missing usage return' >&2; exit 1; fi
build() {
    PATH=/nonexistent "$cc" "$entry" "${args[@]}" --modules units --function-units \
        -j 1 --static --verify --time -o app "$@"
}
run() {
    local status=0
    ./app >usage || status=$?
    test "$status" = "$1"
    grep -q '^usage: coffee2 ' usage
}
build >cold.log 2>&1
run 2
cp app first
test -s units/imports.view
mv coffee unavailable
mkdir -p coffee/driver/src
cp edit "$entry"
build --frozen-imports >changed.log 2>&1
grep -E '^interfaces: [1-9][0-9]* imports, [1-9][0-9]* projected bodies' changed.log
grep -E '^incremental: 1 compiled, [1-9][0-9]* reused' changed.log
run 3
cp app changed
cp orig "$entry"
build --frozen-imports >restored.log 2>&1
cmp first app
run 2
# Regenerate the edited program in the same location with an empty cache.
mv coffee entry-only
mv unavailable coffee
mv units saved
mv app restored
cp edit "$entry"
build >clean.log 2>&1
cmp changed app
run 3
echo 'PASS frozen compiler imports, edited entry, restoration and clean comparison'
