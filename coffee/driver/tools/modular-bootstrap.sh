#!/usr/bin/env bash
# Bootstrap from an installed compiler. Only .cflib files and the ordered
# manifest cross the boundary into the source-free link directory.
set -euo pipefail
if [[ $# != 2 || $1 != /* || ! -x $1 || -z $2 ]]; then
    echo 'usage: modular-bootstrap.sh /absolute/path/to/coffee2 WORK' >&2
    exit 2
fi
unset CDPATH
compiler=$1
mkdir -p -- "$2"
root=$(cd "$2" && pwd -P)
work=$(mktemp -d "$root/bootstrap.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
cd "$(dirname "$0")/../../.."
inc=()
for stage in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$stage/src")
done
entry=coffee/driver/src/main.cf
for gen in 1 2; do
    cache="$work/units$gen"
    image="$work/gen$gen"
    PATH=/nonexistent "$compiler" "$entry" "${inc[@]}" --modules "$cache" -j 2 --verify -o "$image"
    if [[ $gen = 1 ]]; then
        PATH=/nonexistent "$compiler" "$entry" "${inc[@]}" --modules "$cache" -j 2 --verify -o "$image" > "$work/warm.log" 2>&1
        grep -Fq 'manifest hit' "$work/warm.log"
        mkdir "$work/dist"
        cp "$cache"/*.cflib "$cache/modules.manifest" "$work/dist/"
        (
            cd "$work/dist"
            PATH=/nonexistent "$compiler" --link-modules . --verify -o "$work/coffee2"
        )
        cmp "$image" "$work/coffee2"
        compiler="$work/coffee2"
    fi
done
cmp "$work/gen1" "$work/gen2"
cmp "$work/units1/modules.manifest" "$work/units2/modules.manifest"
for file in "$work/dist"/*.cflib; do
    cmp "$file" "$work/units2/${file##*/}"
done
for part in lexer parser typer lower link main; do
    files=("$work/dist/${part}_"*.cflib)
    test -s "${files[0]}"
done
# The modular compiler must also reproduce the ordinary single-object seed.
PATH=/nonexistent "$work/gen2" "$entry" "${inc[@]}" -j 1 --verify -o "$work/whole"
cmp "$1" "$work/whole"

# Compare reachable data dependencies too. Source imports alone cannot
# catch a lower layer that refers back to storage in the entry object.
"$1" coffee/driver/tools/module_graph.cf "${inc[@]}" -j 1 --static --verify -o "$work/module-graph"
"$work/module-graph" "$entry" "${inc[@]}" --modules "$work/units1" > "$work/graph.tsv"
# Conservative name dependencies can close a cycle even when all imports
# point downwards. Keep the concrete evidence for any new back edge.
"$work/module-graph" "$entry" "${inc[@]}" --modules "$work/units1" --owners \
    --build-plan --explain-cycles --contract-owner driver > "$work/owners.plan"
awk -F '\t' '
    $1 == "plan" && $2 == "owner" && $3 == "import+key+object" {
        print
        if ($5 == 8 && $6 == 0) ok=1
    }
    $1 == "cycle-edge" { print > "/dev/stderr" }
    $1 == "contract" && $4 > 0 && $5 > 0 && $6 > 0 { contract=1 }
    END { if (!ok || !contract) exit 1 }
' "$work/owners.plan"
# The distribution includes runtime units. Compare the source-to-source
# symbol edges in the same order, excluding both ends of a runtime edge.
(cd "$work/dist" && PATH=/nonexistent "$work/module-graph" --link-modules . > "$work/dist.tsv")
n=$(awk -F '\t' '$1=="unit"{++n}END{print n+0}' "$work/graph.tsv")
grep $'^symbol\t' "$work/graph.tsv" > "$work/regular.symbols"
awk -v n="$n" -F '\t' '$1=="symbol" && $2<n && $3<n' "$work/dist.tsv" > "$work/dist.symbols"
test -s "$work/regular.symbols"
cmp "$work/regular.symbols" "$work/dist.symbols"
awk -F '\t' '
    $1 == "storage" { if ($2 != $3) exit 1; ++globals }
    $1 == "summary" && $2 == "owner" && $3 ~ /^(import|object|live|code)$/ {
        print
        if ($4 != 8 || $6 != 8 || $7 != 0) exit 1
        ++layers
    }
    END { if (!globals || layers != 4) exit 1 }
' "$work/graph.tsv"
sha256sum "$work/gen1" "$work/coffee2" "$work/gen2" "$work/whole"
echo "PASS modular fixed point, source-free link and whole compiler in $work"
