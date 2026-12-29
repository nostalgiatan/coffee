#!/usr/bin/env bash
# Native Windows and macOS. Exercise a single warm cache across failures.
set -euo pipefail
unset CDPATH
if [[ $# != 3 || -z ${2:-} ]]; then
    echo "usage: $0 COMPILER OUT {x86_64,aarch64}-{windows,macos}" >&2
    exit 2
fi
target=$3
case "$target" in
    x86_64-windows|aarch64-windows) foreign=${target%-*}-macos ;;
    x86_64-macos|aarch64-macos) foreign=${target%-*}-windows ;;
    *) echo "unsupported native target: $target" >&2; exit 2 ;;
esac
compiler=$(command -v -- "$1")
compiler="$(cd "$(dirname "$compiler")" && pwd)/$(basename "$compiler")"
mkdir -p -- "$2"
run=$(mktemp -d "$(cd "$2" && pwd)/incremental.XXXXXXXX")
echo "Artifacts in $run"
cd "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
mkdir lib
printf '%s\n' 'from value import value' 'def main() -> int: return value()' > entry.cf
echo 'def value() -> int: return 41' > lib/value.cf
base=(entry.cf -I lib --verify --time -o app.exe)
cached=(--incremental cache)
hit='^incremental: 0 compiled, 2 reused \(manifest hit\)'
miss='^incremental: [0-2] compiled, [0-2] reused[[:space:]]*$'

check() {
    local log=$1.log expected=$2 pattern=$3 status=0
    shift 3
    PATH="$PWD" "$compiler" "${base[@]}" "$@" > "$log" 2>&1 || status=$?
    if [[ $status != "$expected" ]] || { [[ -n $pattern ]] && ! grep -Eq "$pattern" "$log"; }; then
        cat "$log" >&2
        echo "FAIL $log: exit $status, expected $expected /$pattern/" >&2
        exit 1
    fi
}

# Explicit and implicit native targets give identical images but distinct
# command lines. A foreign target must never consume or replace a warm hit.
check cold 0 "$miss" "${cached[@]}"
cp app.exe original.exe
check warm 0 "$hit" "${cached[@]}"
check explicit 0 "$miss" "${cached[@]}" --target="$target"
cmp original.exe app.exe
check explicit-warm 0 "$hit" "${cached[@]}" --target="$target"
check foreign 2 'error: --incremental requires' "${cached[@]}" --target="$foreign"
check duplicate 2 'choose one build directory' "${cached[@]}" --incremental other
check missing 2 'missing option argument' --incremental
check empty 2 'empty argument|non-empty build directory' --incremental ''
test ! -e other
cp entry.cf not-a-directory
check regular-file 1 '' --incremental not-a-directory
cmp entry.cf not-a-directory
mv entry.cf saved.cf
check no-entry 1 'cannot read' "${cached[@]}" --target="$target"
mv saved.cf entry.cf
cmp original.exe app.exe
check preserved 0 "$hit" "${cached[@]}" --target="$target"
check implicit 0 "$miss" "${cached[@]}"

# Break one artifact at a time. Verify the exact repair and the next hit.
for file in cache/build.manifest cache/modules.manifest cache/value_*.o cache/value_*.key app.exe; do
    test -s "$file"
    cp "$file" saved
    printf 'torn' > "$file"
    check "repair-${file##*/}" 0 "$miss" "${cached[@]}"
    cmp saved "$file"
    cmp original.exe app.exe
    check "warm-${file##*/}" 0 "$hit" "${cached[@]}"
done

# A previously absent local candidate now shadows -I lib. A bad edit
# cannot return stale success, and must leave the last good program intact.
echo 'def value() -> int: return 42' > value.cf
check shadow 0 "$miss" "${cached[@]}"
cp app.exe changed.exe
rc=0
./changed.exe || rc=$?
test "$rc" = 42
check shadow-warm 0 "$hit" "${cached[@]}"
mv value.cf good.cf
echo 'def value() -> int: return missing()' > value.cf
check invalid 1 'scope error E200' "${cached[@]}"
cmp changed.exe app.exe
mv good.cf value.cf
check restored 0 "$hit" "${cached[@]}"
mv value.cf offline.cf
check fallback 0 "$miss" "${cached[@]}"
cmp original.exe app.exe
check fallback-warm 0 "$hit" "${cached[@]}"
echo "PASS $target incremental cache repairs, import shadowing and rejected inputs"
