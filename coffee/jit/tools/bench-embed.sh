#!/usr/bin/env bash
# Each C host runs ten batches. See ../ISOLATION.md for the measurement protocol.
set -euo pipefail
export LC_ALL=C
jit=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$jit/../.." && pwd)
bin=$(realpath "${1:-$root/target/coffee-seed}")
size=${2:-100}
if (( $# > 2 )) || [[ ! $size =~ ^[1-9][0-9]{0,5}$ && $size != 1000000 ]]; then
    echo "usage: $0 [tool-dir [cycles-per-batch]]" >&2
    exit 2
fi
mkdir -p "$root/target"
work=$(mktemp -d "$root/target/embed.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
cd "$work"
"$jit/tools/build-lib.sh" "$bin/coffee2" lib
printf 'c def compute(x: int) -> int:\n' > api.cfc
for k in 1 2; do
    printf 'c def compute(x: int) -> int:\n    return x + %s\n' "$k" > "v$k.cf"
done
printf 'from api import compute of c\n\nc def run(x: int) -> int:\n    return compute(x) * 2\n' > caller.cf
printf 'c def other(x: int) -> int:\n    return x\n' > other.cf
printf 'c def run(x: int) -> int:\n' > middle.cfc
printf 'from middle import run of c\n\nc def outer(x: int) -> int:\n    return run(x) + 3\n' > outer.cf
for name in v1 v2 caller other outer; do
    "$bin/coffee2" "$name.cf" -j 1 -I . --emit-lib=runtime -o "$name.cflib"
done
cc -pthread -Wall -Wextra -O2 -I lib "$jit/tests/embed_churn.c" lib/libcfjit.a -o churn
echo 'mode cycles us_per_cycle maps vm_KiB rss_KiB'
for mode in unload replace rollback close; do
    ./churn "$mode" "$size"
done
cc -pthread -Wall -Wextra -O2 -I lib "$jit/tests/embed_churn.c" -Llib -lcfjit -o hot
LD_LIBRARY_PATH="$PWD/lib" ./hot hot
LD_LIBRARY_PATH="$PWD/lib" ./hot chain
if [[ ${CFJIT_BENCH_WIDE:-0} == 1 ]]; then
    LD_LIBRARY_PATH="$PWD/lib" ./hot sparse
    LD_LIBRARY_PATH="$PWD/lib" ./hot late
fi
"$bin/coffee2" "$jit/tools/map_work.cf" -j 1 -O1 --verify --emit-lib=runtime -o map.cflib
"$bin/coffee2" "$jit/tools/bench_map.cf" -I "$jit/tools" -I "$root/coffee/lexer/src" -I lib -j 1 -O1 --verify --static --no-cc -o bench_map
./bench_map
