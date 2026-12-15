#!/usr/bin/env bash
# Run from a Linux x86-64 host with both qemu-user runners on PATH.
set -euo pipefail
unset CDPATH
if [[ $# != 2 || $1 != /* || ! -x $1 || -z $2 ]]; then
    echo 'usage: cross-modular-bootstrap.sh /absolute/path/to/coffee2 WORK' >&2
    exit 2
fi
compiler=$1
mkdir -p -- "$2"
base=$(cd "$2" && pwd -P)
work=$(mktemp -d "$base/cross-modular.XXXXXXXX")
echo "Artifacts in $work"
cd "$(dirname "$0")/../../.."
root=$PWD
cp "$compiler" "$work/host"
export TMPDIR="$work" TMP="$work" TEMP="$work"

reject() {
    local reason=$1 rc=0
    shift
    PATH=/nonexistent "$work/host" "$@" -o rejected > rejection.log 2>&1 || rc=$?
    if [[ $rc != 1 || -e rejected ]] || ! grep -Fq "$reason" rejection.log; then
        cat rejection.log >&2
        echo "Expected rejection: $reason (exit $rc)" >&2
        exit 1
    fi
}

for arch in aarch64 riscv64; do
    runner=$(command -v "qemu-$arch")
    dir="$work/$arch"
    mkdir -p "$dir/producer" "$dir/dist"
    cd "$dir/producer"
    inc=()
    for stage in driver ir ld own types sema parser lexer; do
        mkdir -p "coffee/$stage"
        cp -R "$root/coffee/$stage/src" "coffee/$stage/"
        inc+=(-I "coffee/$stage/src")
    done
    flags=(--target="$arch-linux" --static --verify -j 1)
    PATH=/nonexistent "$work/host" coffee/driver/src/main.cf "${inc[@]}" \
        "${flags[@]}" --modules units -o "$dir/direct"
    cp units/*.cflib units/modules.manifest "$dir/dist/"
    cd "$dir/dist"
    # Invalidate the original paths to both production inputs and caches.
    mv "$dir/producer" "$dir/offline"
    link=(--link-modules . "${flags[@]}")
    reject 'incompatible modules.manifest' --link-modules . --target=x86_64-linux -j 1
    main=(main_*.cflib)
    test -s "${main[0]}"
    mv "${main[0]}" ../missing
    reject 'changed or missing library' "${link[@]}"
    mv ../missing "${main[0]}"
    PATH=/nonexistent "$work/host" "${link[@]}" -o ../rebuilt
    cmp ../direct ../rebuilt
    PATH=/nonexistent "$runner" ../rebuilt "${link[@]}" -o ../guest
    cmp ../direct ../guest
    echo "PASS $arch-linux host and guest source-free links, wrong target and missing unit"

    # Reuse the guest compiler and exercise the target's own relocations.
    mkdir "$dir/literals"
    cd "$dir/literals"
    for letter in a b a; do
        printf 'def main() -> int:\n    let s = "%s"\n    return int(s[0])\n' "$letter" > main.cf
        PATH=/nonexistent "$runner" ../guest main.cf "${flags[@]}" -O0 --modules units --time -o app > build.log 2>&1
        if [[ -f cold ]]; then
            grep -F 'replayed static link (one object)' build.log
        else
            cp app cold
        fi
        PATH=/nonexistent "$work/host" --link-modules units "${flags[@]}" -o fresh
        cmp app fresh
        rc=0
        "$runner" ./app || rc=$?
        test "$rc" = "$(printf '%d' "'$letter")"
    done
    cmp app cold
    echo "PASS $arch-linux guest string edit, full relink and restoration"
done
