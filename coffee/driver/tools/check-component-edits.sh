#!/usr/bin/env bash
# Build the real compiler, then change and restore two non-entry units.
set -euo pipefail
cc=${1:?pass an absolute path to coffee2}
[[ $cc == /* && -x $cc ]] || { echo "Expected an absolute executable path" >&2; exit 2; }
mode=${COMPONENT_MODE:-frozen}
case "$mode" in
    live|frozen) ;;
    *) echo "COMPONENT_MODE must be frozen or live" >&2; exit 2 ;;
esac
mkdir -p "${2:?pass a private work directory}"
dir=$(cd "$2" && pwd -P)
work=$(mktemp -d "$dir/components.XXXXXXXX")
echo "mode=$mode work=$work"
export TMPDIR="$work" TMP="$work" TEMP="$work" LC_ALL=C
cd "$(dirname "$0")/../../.."
args=()
for pkg in driver ir ld own types sema parser lexer; do
    mkdir -p "$work/project/coffee/$pkg"
    cp -R "coffee/$pkg/src" "$work/project/coffee/$pkg/src"
    args+=(-I "coffee/$pkg/src")
done
cd "$work/project"
entry=coffee/driver/src/main.cf
printf '%s\n' 'def main() -> int:' '    return 10 | 7 & 6' >../probe.cf

build() {
    local label=$1
    shift
    PATH=/nonexistent "$cc" "$entry" "${args[@]}" --modules units --function-units \
        -j 1 --static --verify --time -o app "$@" >"../$label.log" 2>&1 ||
        { cat "../$label.log" >&2; exit 1; }
    echo "$label"
    grep '^incremental:' "../$label.log"
}

probe() {
    local label=$1 want=$2 rc=0
    PATH=/nonexistent ./app ../probe.cf --static --verify -j 1 -o "../$label.probe"
    "../$label.probe" || rc=$?
    echo "$label probe=$rc expected=$want"
    test "$rc" = "$want"
}

# Check the cache file and its name in the actual link manifest.
check_unit() {
    test -s "$1"
    local name=${1##*/}
    grep -aFq "${name%.cflib}" units/modules.manifest
}

build cold
grep -Eq '^incremental: [1-9][0-9]* compiled, 0 reused' ../cold.log
test -s units/imports.view
probe cold 14
cp app ../baseline
for pkg in lexer parser; do
    files=(units/"$pkg"_????????.cflib)
    test "${#files[@]}" = 1
    check_unit "${files[0]}"
    echo "$pkg unit=${files[0]}"
    cp "${files[0]}" "../$pkg.baseline"
done

# Compare the compiler and the selected unit with a cache-empty build
# in the same working directory. Continue only with the incremental state.
compare_clean() {
    local label=$1 want=$2 unit=$3
    mv units ../saved-units
    mv app ../saved-app
    build "$label.clean"
    grep -Eq '^incremental: [1-9][0-9]* compiled, 0 reused' "../$label.clean.log"
    check_unit "$unit"
    cmp ../saved-app app
    cmp "../saved-units/${unit#units/}" "$unit"
    probe "$label.clean" "$want"
    rm -rf -- units
    mv ../saved-units units
    mv ../saved-app app
}

exercise() {
    local pkg=$1 want=$2
    local src="coffee/$pkg/src" file="coffee/$pkg/src/$pkg.cf"
    local unit=(units/"$pkg"_????????.cflib)
    local flags=() phase label
    cp "$file" "../$pkg.orig"
    if [[ $pkg == lexer ]]; then
        sed '/^def op1_kind(/,/^def continues_line(/s/^        return int(Tk.Pipe)$/        return int(Tk.Caret)/' \
            "../$pkg.orig" >"../$pkg.edit"
    else
        sed '/^def bin_prec(/,/^class Ast:/s/^        return 5$/        return 8/' \
            "../$pkg.orig" >"../$pkg.edit"
    fi
    if cmp -s "../$pkg.orig" "../$pkg.edit"; then
        echo "Missing $pkg edit site" >&2
        exit 1
    fi
    if [[ $mode == frozen ]]; then
        flags=(--frozen-imports --edit-module "$src")
    fi
    for phase in edit orig; do
        label="$pkg.$phase"
        cp "../$label" "$file"
        if [[ $mode == frozen ]]; then
            mv coffee ../offline
            mkdir coffee
            mv "../offline/$pkg" coffee/
            test ! -e "$entry"
            test -f "$file"
        fi
        build "$label" "${flags[@]}"
        grep -Eq '^incremental: 1 compiled, [1-9][0-9]* reused' "../$label.log"
        check_unit "$unit"
        if [[ $phase == edit ]]; then
            if cmp -s "../$pkg.baseline" "$unit"; then
                echo "$pkg unit did not change" >&2
                exit 1
            fi
        else
            want=14
            cmp ../baseline app
            cmp "../$pkg.baseline" "$unit"
        fi
        probe "$label" "$want"
        if [[ $mode == frozen ]]; then
            mv "coffee/$pkg" ../offline/
            rmdir coffee
            mv ../offline coffee
        fi
        compare_clean "$label" "$want" "$unit"
    done
}
exercise lexer 12
exercise parser 6
echo "PASS $mode compiler component edits and restorations"
