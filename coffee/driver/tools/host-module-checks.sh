#!/usr/bin/env bash
# Linux cross-builds and native Windows/macOS module round trips.
set -euo pipefail
unset CDPATH
if [[ $# != 2 && ( $# != 3 || ${3:-} != --native ) ]] || [[ -z ${2:-} ]]; then
    echo "usage: $0 COMPILER OUT [--native]" >&2
    exit 2
fi
compiler=$(command -v -- "$1")
tools=$(cd "$(dirname "$0")" && pwd)
compiler="$(cd "$(dirname "$compiler")" && pwd)/$(basename "$compiler")"
test -x "$compiler"
mkdir -p -- "$2"
work=$(mktemp -d "$(cd "$2" && pwd)/host-modules.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
echo "Artifacts in $work"
cd "$work"
mkdir src
cat > src/score.cf <<'CF'
let total: int = 39

def add(n: int) -> int:
    total += n
    return total

def score() -> int:
    when target.os == "windows":
        return add(1)
    elif target.os == "macos":
        return add(2)
    else:
        return add(3)
CF
cat > src/entry.cf <<'CF'
from score import score

def main() -> int:
    when target.os == "windows":
        return score() + 2
    elif target.os == "macos":
        return score() + 1
    else:
        return score()
CF

flags=(-j 1 --no-cc --verify)
# Build a separate fixture to keep the ordinary per-file cache checks.
split_roundtrip() (
    mkdir "$1"
    cd "$1"
    shift
    cat > split.cf <<'CF'
def base() -> int:
    return 38
def score() -> int:
    return base() + 1
def main() -> int:
    return score() + 2
CF
    for value in 38 39; do
        if [[ $value == 39 ]]; then
            sed 's/return 38/return 39/' split.cf > changed
            mv changed split.cf
        fi
        "$compiler" split.cf "${flags[@]}" "$@" --function-units --modules units --time -o direct.exe > build.log 2>&1 || { cat build.log; exit 1; }
        grep -F 'function units: 2 split' build.log
        "$compiler" split.cf "${flags[@]}" "$@" --function-units --modules dev --dev-link --time -o dev.exe > dev.log 2>&1 || { cat dev.log; exit 1; }
        if [[ $# == 0 ]]; then
            "$compiler" split.cf "${flags[@]}" --function-units --incremental local --dev-link --time -o local.exe
            cmp dev.exe local.exe
        fi
        "$compiler" --link-modules dev "${flags[@]}" "$@" --incremental dev-slots --dev-link --time -o saved.exe > dev-slots.log 2>&1 || { cat dev-slots.log; exit 1; }
        cmp dev.exe saved.exe
        if [[ $value == 39 ]]; then
            for log in dev.log dev-slots.log; do
                grep -E 'replayed PE text layout|reused Mach-O text capacities' "$log"
            done
            "$compiler" split.cf "${flags[@]}" "$@" --function-units --modules fresh --dev-link -o fresh.exe
            cmp fresh.exe dev.exe
        fi
    done
    grep -F '1 compiled, 2 reused' build.log
    mkdir dist
    cp units/{*.cflib,modules.manifest} dist/
    mv split.cf units/
    "$compiler" --link-modules dist "${flags[@]}" "$@" -o relinked.exe
    cmp direct.exe relinked.exe
    if [[ $# == 0 ]]; then
        check_image dev.exe
        rc=0
        ./dev.exe || rc=$?
        test "$rc" = 42
        check_image relinked.exe
        rc=0
        ./relinked.exe || rc=$?
        test "$rc" = 42
    fi
)
# Exercise the native source spelling without --no-cc or an explicit job count.
native_incremental() (
    cp -R src live
    cd live
    build=(entry.cf --incremental "source cache" --verify --time -o live.exe)
    rebuild() {
        PATH="$PWD" "$compiler" "${build[@]}" > live.log 2>&1 || { cat live.log; exit 1; }
        grep -E "^incremental: $1" live.log || { cat live.log; exit 1; }
    }
    rebuild '2 compiled, 0 reused'
    cmp ../direct.exe live.exe
    test -s "source cache/modules.manifest"
    rebuild '0 compiled, 2 reused \(manifest hit\)'

    # A damaged module must invalidate a hit even with a good executable.
    member=("source cache"/score_*.cflib)
    cp "${member[0]}" original.cflib
    printf 'broken' > "${member[0]}"
    rebuild '1 compiled, 1 reused'
    cmp original.cflib "${member[0]}"
    rebuild '0 compiled, 2 reused \(manifest hit\)'

    sed 's/= 39/= 40/' score.cf > changed
    mv changed score.cf
    rebuild '[12] compiled,'
    "$compiler" entry.cf "${flags[@]}" --modules fresh -o fresh.exe
    cmp fresh.exe live.exe
    rebuild '0 compiled, 2 reused \(manifest hit\)'
    check_image live.exe
    rc=0
    ./live.exe || rc=$?
    test "$rc" = 43

    reject_source() {
        local reason=$1 status=0
        shift
        "$compiler" entry.cf --incremental bad "$@" -o reject.exe > reject.log 2>&1 || status=$?
        if [[ $status != 2 || -e reject.exe || -e bad ]] || ! grep -Fq -- "$reason" reject.log; then
            cat reject.log >&2
            echo "Expected --incremental rejection for $*, got status $status" >&2
            exit 1
        fi
    }
    if [[ $(uname -s) == Darwin ]]; then
        native=x86_64-macos
        if [[ $(uname -m) == arm64 ]]; then native=aarch64-macos; fi
    else
        native=x86_64-windows
        if [[ $PE_MACHINE == aa64 ]]; then native=aarch64-windows; fi
    fi
    other=aarch64-${native#*-}
    if [[ $native == aarch64-* ]]; then other=x86_64-${native#*-}; fi
    for option in --emit-obj --emit-flat --emit-lib --emit-lib=runtime --shared --dynamic --static -g --sandbox --target=x86_64-linux --target="$other"; do
        reject_source 'error: --incremental requires' "$option"
    done
    reject_source '--frozen-imports requires --modules' --frozen-imports
    reject_source 'choose one build directory' --modules units
    reject_source '-j 1' -j 2

    bash "$tools/check-host-incremental.sh" "$compiler" "$work" "$native"
)
if [[ ${3:-} == --native ]]; then
    check_image() {
        if [[ $(uname -s) == Darwin ]]; then
            test -x "$1"
            lipo "$1" -verify_arch "$(uname -m)"
            codesign --verify --strict "$1"
        else
            # Read the PE machine independently of the compiler. ARM64
            # Windows may otherwise run the x64 sample under emulation.
            local pe machine
            pe=$(od -An -tu4 -j60 -N4 "$1")
            machine=$(od -An -tx2 -j"$((pe + 4))" -N2 "$1")
            test "${machine// /}" = "${PE_MACHINE:?set the expected PE machine}"
        fi
    }
    split_roundtrip native-split
    mkdir dist
    for run in 1 2; do
        "$compiler" src/entry.cf "${flags[@]}" --modules "unit cache" --time -o direct.exe > build.log 2>&1 || { cat build.log; exit 1; }
    done
    grep -F '(manifest hit)' build.log
    check_image direct.exe
    native_incremental
    cp "unit cache/"{*.cflib,modules.manifest} dist/
    mv src offline
    mv "unit cache" offline/units
    relink=(--link-modules dist "${flags[@]}" --incremental "native slots" --time -o rebuilt.exe)
    for state in 'native link' 'image hit' 'image restored'; do
        if [[ $state == 'image restored' ]]; then mv rebuilt.exe saved.exe; fi
        "$compiler" "${relink[@]}" > run.log 2>&1 || { cat run.log; exit 1; }
        grep -F "($state)" run.log
        cmp direct.exe rebuilt.exe
        check_image rebuilt.exe
    done
    mv dist/score_*.cflib offline/
    rc=0
    "$compiler" "${relink[@]}" > missing.log 2>&1 || rc=$?
    test "$rc" = 1
    grep -F 'changed or missing library' missing.log
    cmp direct.exe rebuilt.exe
    rc=0
    ./rebuilt.exe || rc=$?
    test "$rc" = 42
    exit 0
fi
# Exercise the fixture natively before testing foreign binary reproducibility.
"$compiler" src/entry.cf "${flags[@]}" -o native
rc=0
./native || rc=$?
[[ $rc == 42 ]] || { echo "native returned $rc, expected 42" >&2; exit 1; }

reject() {
    local target=$1 name=$2 reason=$3 status=0
    "$compiler" --link-modules . --target="$target" "${flags[@]}" \
        -o "../$name" > "../$name.log" 2>&1 || status=$?
    if [[ $status != 1 || -e ../$name ]] || ! grep -Fq "$reason" "../$name.log"; then
        cat "../$name.log" >&2
        echo "Expected $name rejection for $target, got status $status" >&2
        exit 1
    fi
}

for target in {x86_64,aarch64}-{windows,macos}; do
    split_roundtrip "$target-split" --target="$target"
    mkdir -p "$target/dist"
    cp -R src "$target/producer"
    (
        cd "$target/producer"
        "$compiler" entry.cf --modules units --target="$target" "${flags[@]}" --time -o ../direct
        test -s ../direct
        "$compiler" entry.cf --modules units --target="$target" "${flags[@]}" --time -o ../direct > warm.log 2>&1
        grep -F '(manifest hit)' warm.log
        cp units/*.cflib units/modules.manifest ../dist/
        cp ../direct ../original
        sed 's/= 39/= 40/' score.cf > changed
        mv changed score.cf
        "$compiler" entry.cf --modules units --target="$target" "${flags[@]}" --time -o ../direct
        mv ../direct ../edited
        mv ../original ../direct
        status=0
        cmp -s ../direct ../edited || status=$?
        test "$status" = 1
        cd ../dist
        mv ../producer ../offline
        relink=(--target="$target" "${flags[@]}" --incremental ../slots --time -o ../rebuilt)
        for state in 'native link' 'image hit' 'image restored'; do
            if [[ $state == 'image restored' ]]; then mv ../rebuilt ../saved; fi
            "$compiler" --link-modules . "${relink[@]}" > ../run.log 2>&1
            grep -F "($state)" ../run.log
            cmp ../direct ../rebuilt
        done
        cp ../offline/units/{*.cflib,modules.manifest} .
        "$compiler" --link-modules . "${relink[@]}" > ../edit.log 2>&1
        grep -F '1 generated, 1 reused (native link)' ../edit.log
        cmp ../edited ../rebuilt
        other=windows
        if [[ $target == *-windows ]]; then other=macos; fi
        reject "${target%-*}-$other" wrong-os 'incompatible modules.manifest'
        other=x86_64
        if [[ $target == x86_64-* ]]; then other=aarch64; fi
        reject "$other-${target#*-}" wrong-cpu 'incompatible modules.manifest'
        member=(score_*.cflib)
        test -s "${member[0]}"
        mv "${member[0]}" ../removed.cflib
        reject "$target" missing 'changed or missing library'
        mv ../removed.cflib "${member[0]}"
        echo "PASS $target identical image, rejected wrong OS and missing score"
    )
done
