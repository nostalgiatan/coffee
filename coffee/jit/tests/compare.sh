#!/bin/sh
# Runs each test file of a stage directory natively and through cfjit and compares the exit code
# and the output. usage: compare.sh <coffee2> <cfjit> <stage dir> [files...]
# For another machine: JITRUN=qemu-aarch64 CFLIBARGS=--target=aarch64 (cfjit built for that machine)
# With SANDBOX=1 cfjit runs the code in the sandbox (stdin, stdout and stderr only).
c2=$1; jit=$2; dir=$3; shift 3
inc=""
incs=$(grep '^include' "$dir/coffee.toml" | tail -1 | sed 's/.*\[\(.*\)\].*/\1/' | tr -d '",' )
for d in $incs; do inc="$inc -I $dir/$d"; done
base=${TMPDIR:-"$PWD/target"}
mkdir -p "$base" || exit 1
tmp=$(mktemp -d "$base/compare.XXXXXXXX") || exit 1
tmp=$(cd "$tmp" && pwd) || exit 1
trap 'rm -rf -- "$tmp"' EXIT
sbx=""
[ "$SANDBOX" = 1 ] && sbx="--sandbox"
[ "$SANDBOX" = base ] && sbx="--sandbox=base"
[ "$#" -gt 0 ] || set -- "$dir"/tests/test_*.cf
pass=0; fail=0
for f do
  n=$(basename "$f" .cf)
  out="$tmp/$n"
  "$c2" -j 1 "$f" $inc --static -o "$out.nat" >"$out.cerr" 2>&1 || { echo "SKIP $n (no native build)"; continue; }
  "$c2" -j 1 "$f" $inc --emit-lib=runtime $CFLIBARGS -o "$out.cflib" >"$out.cerr" 2>&1 || { echo "NOCFLIB $n"; fail=$((fail+1)); continue; }
  (cd "$dir" && timeout 60 "$out.nat" >"$out.o1" 2>/dev/null)
  native=$?
  (cd "$dir" && timeout 60 $JITRUN "$jit" "$out.cflib" $sbx $JITARGS >"$out.o2" 2>/dev/null)
  guest=$?
  if [ "$native" -eq "$guest" ] && [ "$guest" -ne 124 ] && cmp -s "$out.o1" "$out.o2"; then
    pass=$((pass+1))
  else
    echo "DIFF $n native=$native jit=$guest"
    fail=$((fail+1))
  fi
done
echo "pass $pass fail $fail"
[ "$pass" -gt 0 ] && [ "$fail" -eq 0 ]
