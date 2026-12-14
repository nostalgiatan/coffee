#!/bin/bash
# usage: corpus-x86.sh <coffee2> <outdir>   compiles a corpus and writes one sha256 line per output
# Compare two compilers by running this once per compiler on the same, unchanged tree and diffing the two .sha files.
# The output is about 850 MB: give a directory on disk (not /tmp, which is memory), and delete it after comparing the .sha files.
C=$(realpath "${1:?path to coffee2}") || exit 1
O=$(realpath -m "${2:?new output directory}") || exit 1
[[ -x "$C" && ! -e "$O" ]] || { echo "need an executable compiler and a new output directory" >&2; exit 2; }
mkdir -p "$O" || exit 1
cd "$(dirname "$(realpath "$0")")/../.." || exit 1
INC="-I driver/src -I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src"
$C driver/src/main.cf $INC --static -o $O/compiler.static 2>/dev/null
$C driver/src/main.cf $INC -O0 --emit-obj -o $O/compiler.O0 2>/dev/null
$C driver/src/main.cf $INC --emit-lib=runtime -o $O/compiler.cflib 2>/dev/null
for d in lexer parser sema types own ir ld jit driver tea; do
  inc=$(grep '^include' $d/coffee.toml | tail -1 | sed 's/.*\[\(.*\)\].*/\1/' | tr -d '",')
  I=""; for x in $inc; do I="$I -I $d/$x"; done
  for f in $d/tests/test_*.cf; do
    n=$d.$(basename $f .cf)
    $C $f $I --static -o $O/$n.static 2>/dev/null
    $C $f $I --emit-lib=runtime -o $O/$n.cflib 2>/dev/null
    $C $f $I -O0 --emit-obj -o $O/$n.O0 2>/dev/null
    $C $f $I -g --emit-obj -o $O/$n.g 2>/dev/null
  done
done
inc=$(grep '^include' compat/coffee.toml | tail -1 | sed 's/.*\[\(.*\)\].*/\1/' | tr -d '",'); I=""; for x in $inc; do I="$I -I compat/$x"; done
for f in compat/tests/*.cf; do n=compat.$(basename $f .cf); $C $f $I --static -o $O/$n.static 2>/dev/null; $C $f $I --emit-lib=runtime -o $O/$n.cflib 2>/dev/null; done
# Use repository inputs and the JIT next to the selected compiler.
J=$(dirname "$C")/cfjit
for f in ir/bench/{fib,bits,matmul,sieve}.cf; do
  n=$(basename "$f" .cf)
  "$C" "$f" -I lexer/src --static -o "$O/x.$n.static" || exit 1
  "$C" "$f" -I lexer/src --emit-lib=runtime -o "$O/x.$n.cflib" || exit 1
  if [ -x "$J" ]; then
    for m in "" --sandbox --sandbox=base; do "$J" "$O/x.$n.cflib" $m --no-run --cache >/dev/null || exit 1; done
  fi
done
(cd $O && sha256sum * | sort -k2 > ../$(basename $O).sha)
echo "$(wc -l < $O/../$(basename $O).sha) outputs"
