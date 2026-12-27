#!/usr/bin/env bash
# From the root of a trusted checkout, compare committed revisions only.
set -euo pipefail
[[ $(uname -sm) == "Linux x86_64" ]]
out=$(realpath -m "${1:?output directory}")
round=${2:-1}
# Harness-only commits should still compare two different implementations.
runtime=$(git log -1 --format=%H -- coffee/jit/src coffee/jit/posix coffee/jit/bindings/rust/src coffee/ir/src coffee/driver/src)
previous=${3:-$runtime^}
[[ $round == 1 || $round == 2 ]]
mkdir "$out"
root=$PWD
jit=$root/coffee/jit
perf=$jit/tools/perf
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
unset CFJIT_LIB_DIR_X86_64_UNKNOWN_LINUX_GNU
cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
{ uname -a; lscpu; rustc -Vv; cc --version; clang --version; python3 -V; echo "CPU $cpu"; } > "$out/environment.txt"
build() {
    local rev=$1 dst=$work/$1 src=$work/$1/src
    mkdir -p "$src"
    git rev-parse --verify "$2^{commit}" > "$out/$rev.rev"
    git archive "$(cat "$out/$rev.rev")" coffee library | tar -x -C "$src"
    bash "$src/coffee/driver/tools/build-from-seed.sh" "$dst"
    bash "$src/coffee/jit/tools/build-lib.sh" "$dst/coffee2" "$dst"
    local binding=$src/coffee/jit/bindings/rust
    mkdir -p "$binding/examples"
    cp "$perf/consumer.rs" "$binding/examples/perf.rs"
    CFJIT_LIB_DIR="$dst" cargo build --release --locked --offline --target-dir "$dst/cargo" \
        --manifest-path "$binding/Cargo.toml" --example perf --bin cfjit-host
    cp "$dst/cargo/release/"{examples/perf,cfjit-host} "$dst/"
    (cd "$dst" && sha256sum coffee2 cfjit libcfjit.so libcfjit.a cfjit-host perf > "$out/$rev.sha256")
}
build candidate HEAD
build previous "$previous"
cmp "$work/candidate/seed" "$work/candidate/coffee2"
cmp "$work/candidate/committed-aarch64" "$work/candidate/seed-aarch64"
export PATH="$work/candidate:$PATH"
(cd coffee/ir && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_image*.cf tests/test_cflib*.cf)
(cd coffee/jit && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_embed*.cf tests/test_exports.cf tests/test_image_copy.cf tests/test_parallel.cf tests/test_isolated.cf)
bash "$jit/tools/test-bindings.sh"
cd "$work"
clang -std=c11 -O3 -fPIC -shared "$perf/cold.c" -o cold-clang.so
clang -std=c11 -O2 -Wall -Wextra -Werror "$perf/first.c" -ldl -o first
for side in previous candidate; do
    "$side/coffee2" "$perf/cold.cf" -j 1 -O1 --verify --shared -o "$side/cold.so"
    bash "$perf/kernels/build.sh" "$work/$side"
    sha256sum "$side/cold.so" "$side/kernels" >> "$out/$side.sha256"
done
coffee2 "$perf/cold.cf" -j 1 -O1 --verify --emit-lib=runtime -o cold.cflib
coffee2 "$jit/tests/isolated/sample.cf" -j 1 --verify --emit-lib=runtime -o sample.cflib
coffee2 "$jit/tests/win64/first.cf" -I "$jit/tests/win64" -j 1 --verify --emit-lib=runtime -o first.cflib
# A module whose long public names share a prefix exercises repeated
# symbol interning and the growth of the export table.
for ((i=0; i<128; ++i)); do
    printf 'c def export_with_a_common_prefix_for_lookup_%d(x: int) -> int:\n    return x + %d\n\n' "$i" "$i"
done > wide.cf
coffee2 wide.cf -j 1 --verify --emit-lib=runtime -o wide.cflib
python3 - <<'PY'
from pathlib import Path
payload = 'abcdefghijklmnop' * 4096
Path('payload.cf').write_text('c def probe(i: int) -> int:\n    let s = "' + payload + '"\n    return int(s[i])\n')
PY
coffee2 payload.cf -j 1 --verify --emit-lib=runtime -o payload.cflib
test "$(wc -c < payload.cflib)" -ge 65536
sha256sum *.cflib > "$out/modules.sha256"
cc -std=c11 -O2 -Wall -Wextra -Werror "$jit/tools/bench-lifecycle.c" -pthread -ldl -o lifecycle
cc -std=c11 -O2 -Wall -Wextra -Werror -DTRACE_HEAP "$jit/tools/bench-lifecycle.c" -pthread -ldl -o heap
for side in previous candidate; do
    taskset -c "$cpu" ./heap -r 32 -n 16384 "$side/libcfjit.so" sample.cflib two 42 20 22 \
        > "$out/$side-trace.csv" 2> "$out/$side-heap.csv"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$jit/include" "$jit/tests/embed_reload.c" -ldl -o reload
taskset -c "$cpu" python3 -B "$perf/measure.py" "$out" "$round" "$jit/tests/isolated/sample.cf"
sha256sum --check "$out/modules.sha256"
