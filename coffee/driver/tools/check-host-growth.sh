#!/usr/bin/env bash
# Exercise both host image formats from Linux. No SDK or target runner.
set -euo pipefail
export LC_ALL=C
unset CDPATH
if [[ $# != 2 || $1 != /* || $2 != /* || ! -x $1 ]]; then
    echo "usage: $0 /absolute/compiler /absolute/scratch" >&2
    exit 2
fi
cc=$1
mkdir -p -- "$2"
run=$(mktemp -d "$2/host-growth.XXXXXXXX")
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"

for os in windows macos; do
    offset=32
    if [[ $os == windows ]]; then offset=72; fi
    for cpu in aarch64 x86_64; do
        mkdir "$run/$cpu-$os"
        cd "$run/$cpu-$os"
        flags=(-j 1 --no-cc --verify --target="$cpu-$os" --dev-link --time)
        for step in 1 80 81 shrink; do
            n=$step
            if [[ $step == shrink ]]; then n=1; fi
            {
                echo 'def base(x: int) -> int:'
                echo '    let y = x'
                for ((i=1; i<=n; i++)); do echo "    y = y * y + $i"; done
                echo '    return y'
                echo 'def score() -> int:'
                echo '    return base(3) + 1'
                echo 'def main() -> int:'
                echo '    return score() + 2'
            } > split.cf
            "$cc" split.cf "${flags[@]}" --function-units --modules dev -o direct
            "$cc" --link-modules dev "${flags[@]}" --incremental cached -o saved
            cmp direct saved
            # Three inputs, in physical order. Only the middle one grows.
            read -ra row <<<"$(od -An -tu4 -w28 -j"$offset" -N28 dev/units.layout)"
            if [[ $step == 1 ]]; then
                [[ ${row[0]} == 0 && ${row[2]} == 1 && ${row[4]} == 2 ]]
                first=${row[1]}
                third=${row[5]}
                end=${row[6]}
            else
                [[ ${row[0]} == 0 && ${row[2]} == 2 && ${row[4]} == 1 ]]
                [[ ${row[1]} == "$first" && ${row[3]} == "$third" && ${row[5]} == "$end" ]]
            fi
        done
        printf broken > dev/units.layout
        sed -i 's/base(3)/base(4)/' split.cf
        "$cc" split.cf "${flags[@]}" --function-units --modules dev -o direct
        "$cc" split.cf "${flags[@]}" --function-units --modules fresh -o clean
        cmp direct clean
        echo "PASS $cpu-$os growth, shrink, cached relink and damaged layout"
    done
done
