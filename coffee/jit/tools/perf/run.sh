#!/usr/bin/env bash
# From the root of a trusted checkout, compare committed revisions only.
set -euo pipefail
[[ $(uname -sm) == "Linux x86_64" ]]
out=$(realpath -m "${1:?output directory}")
round=${2:-1}
previous=${3:-c817d1fac5b600de22b1cc42fcb0e20e8fe166be}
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
    if [[ $rev == candidate ]]; then
        cmp "$dst/seed" "$dst/coffee2"
        cmp "$dst/committed-aarch64" "$dst/seed-aarch64"
    fi
    bash "$src/coffee/jit/tools/build-lib.sh" "$dst/coffee2" "$dst"
    client=http_pool_client
    cp "$perf/../../../../library/std/tools/$client.cf" "$src/pool-probe.cf"
    (cd "$src" && "$dst/coffee2" pool-probe.cf -I library -j 1 --verify --static -o "$dst/pool-client")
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
sides=(previous candidate)
if [[ -n ${4:-} ]]; then
    build series "$4"
    sides+=(series)
fi
export PATH="$work/candidate:$PATH"
(cd coffee/driver && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_cli_outputs.cf tests/test_parse_reuse.cf tests/test_time.cf)
(cd coffee/prof && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_phase_session.cf tests/test_trace.cf)
(cd coffee/ir && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_image*.cf tests/test_cflib*.cf tests/test_coff.cf)
(cd coffee/ir && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_opt_{dom,graph_orders,header_edges,schedule_diff,loops,jam,inline_cache}.cf tests/test_modopt_reentry.cf)
(cd coffee/jit && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_embed*.cf tests/test_exports.cf tests/test_image_copy.cf tests/test_parallel.cf tests/test_isolated.cf tests/test_module_bytes.cf tests/test_cim*.cf)
bash "$jit/tools/test-bindings.sh"
cd "$work"
python3 -B "$jit/bindings/rust/test_generate.py"
python3 -B "$perf/managed.py" candidate/coffee2 candidate/libcfjit.so
python3 -B "$jit/tests/check_lazy_cache.py" candidate/coffee2 candidate/libcfjit.so
python3 -B "$perf/../hybrid/check.py" candidate/coffee2 candidate/libcfjit.so
cc -O2 -std=c11 -Wall -Wextra -Werror -pthread "$perf/contention.c" -ldl -o contention
clang -std=c11 -O3 -fPIC -shared "$perf/cold.c" -o cold-clang.so
clang -std=c11 -O2 -Wall -Wextra -Werror "$perf/first.c" -ldl -o first
# Extract the same definition without any other exports.
awk '/^c def / {emit=($3 ~ /^coffee_branch\(/)} emit' "$perf/kernels/work.cf" > scoring.cf
test -s scoring.cf
for side in "${sides[@]}"; do
    "$side/coffee2" "$perf/cold.cf" -j 1 -O1 --verify --shared -o "$side/cold.so"
    bash "$perf/kernels/build.sh" "$work/$side"
    sha256sum "$side"/profile-*.cflib >> "$out/$side.sha256"
    wc -c "$side"/profile-*.cflib > "$out/$side-profile.txt"
    for image in "$side"/profile-*.cflib; do
        "$side/coffee2" --check-lib "$image" --target=x86_64-linux >> "$out/$side-profile.txt"
    done
    "$side/coffee2" scoring.cf -j 1 -O3 --verify --emit-lib=runtime -o "$side/scoring.cflib"
    sha256sum "$side/scoring.cflib" >> "$out/$side.sha256"
    sha256sum "$side/cold.so" "$side/kernels" "$side/work.o" "$side/work.cflib" >> "$out/$side.sha256"
    objdump -d "$side/work.o" "$side/reference.o" > "$out/$side-kernels.asm"
done
# A module whose long public names share a prefix exercises repeated
# symbol interning and the growth of the export table.
for ((i=0; i<128; ++i)); do
    printf 'c def export_with_a_common_prefix_for_lookup_%d(x: int) -> int:\n    return x + %d\n\n' "$i" "$i"
done > wide.cf
python3 - <<'PY'
from pathlib import Path
payload = 'abcdefghijklmnop' * 4096
with Path('branches.cf').open('w') as out:
    for i in range(256):
        print(f"""c def price_{i}(qty: int, unit: int) -> int:
    if qty < {i + 1}:
        return qty * unit
    if unit > {i + 100}:
        return qty * (unit - 1)
    return qty * unit - {i}
""", file=out)
Path('payload.cf').write_text('c def probe(i: int) -> int:\n    let s = "' + payload + '"\n    return int(s[i])\n')
PY
for side in "${sides[@]}"; do
    "$side/coffee2" "$perf/cold.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$side/cold.cflib"
    "$side/coffee2" "$jit/tests/isolated/sample.cf" -j 1 --verify --emit-lib=runtime -o "$side/sample.cflib"
    "$side/coffee2" "$jit/tests/win64/first.cf" -I "$jit/tests/win64" -j 1 --verify --emit-lib=runtime -o "$side/first.cflib"
    "$side/coffee2" wide.cf -j 1 --verify --emit-lib=runtime -o "$side/wide.cflib"
    "$side/coffee2" payload.cf -j 1 --verify --emit-lib=runtime -o "$side/payload.cflib"
    test "$(wc -c < "$side/payload.cflib")" -ge 65536
    "$side/coffee2" "$perf/contention.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$side/contention.cflib"
    "$side/coffee2" "$perf/scope_abi.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$side/scope_abi.cflib"
    ./contention "$side/libcfjit.so" "$side/contention.cflib" > "$out/$side-contention.csv"
done
order=("${sides[@]}")
if [[ $round == 2 ]]; then order[0]=candidate; order[1]=previous; fi
python3 -B "$perf/../../tests/check_source.py" candidate/libcfjit.so
cmp previous/contention.cflib candidate/contention.cflib
printf '%s\n' "${order[@]}" > "$out/demand-order.txt"
for side in "${order[@]}"; do
    # Local comparisons can include revisions older than the scope API.
    if [[ $side == candidate ]] || grep -q 'cfjit_scope_batch_i64(' "$side/src/coffee/jit/include/cfjit.h"; then
        scope_direct=1
        cc -std=c11 -Wall -Wextra -Werror -O2 -pthread "-DCFJIT_PERF_DIRECT=$scope_direct" "$perf/scope.c" "$side/libcfjit.a" -o "$side/scope"
        "$side/scope" "$side/contention.cflib" "$out/$side-groups.csv" > "$out/$side-scope.csv"
    fi
    options=()
    if [[ $side != candidate ]]; then options+=(--baseline); fi
    python3 -B "$perf/sparse.py" "$side/coffee2" "$side/libcfjit.so" "$out/$side-sparse.csv" "${options[@]}"
    python3 -B "$perf/demand.py" "$side/coffee2" "$side/libcfjit.so" "$out/$side-demand.json"
done
sha256sum */*.cflib > "$out/modules.sha256"
if [[ -x previous/scope ]]; then
    taskset -c "$cpu" python3 -B "$perf/callable.py" "$out/callable.csv" "$round"
fi
taskset -c "$cpu" python3 -B "$perf/churn.py" "$out/churn.csv" "$round"
cc -std=c11 -O2 -Wall -Wextra -Werror "$jit/tools/bench-lifecycle.c" -pthread -ldl -o lifecycle
cc -std=c11 -O2 -Wall -Wextra -Werror -DTRACE_HEAP "$jit/tools/bench-lifecycle.c" -pthread -ldl -o heap
for side in "${sides[@]}"; do
    taskset -c "$cpu" "$side/perf" --trace-thread > "$out/$side-thread.csv"
    taskset -c "$cpu" "$side/perf" --trace-wide > "$out/$side-wide-heap.csv"
    taskset -c "$cpu" ./heap -r 32 -n 16384 "$side/libcfjit.so" "$side/sample.cflib" two 42 20 22 \
        > "$out/$side-trace.csv" 2> "$out/$side-heap.csv"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$jit/include" "$jit/tests/embed_reload.c" -ldl -o reload
for side in "${sides[@]}"; do
    ./reload "$side/libcfjit.so" "$side/wide.cflib" > "$out/$side-workspace-reload.txt"
done
taskset -c "$cpu" python3 -B "$perf/measure.py" "$out" "$round" "$jit/tests/isolated/sample.cf" "${sides[@]}"
sha256sum */branches.o > "$out/branches.sha256"
sha256sum --check "$out/modules.sha256"
python3 -B "$perf/../../../../library/std/tools/http_pool_peer.py" candidate/pool-client \
    --baseline previous/pool-client --round "$round" --output "$out/http-pool.csv"
web="$perf/../../../../library/std"
candidate/coffee2 "$web/tools/web_probe.cf" -I "$web/.." -I "$web/src/platform/linux" -j 1 --verify --no-cc -o candidate/web
python3 -B "$web/tools/web_peer.py" candidate/web "$out/web.csv" "$round"
python3 -B "$perf/../../../tea/tools/check_libtea.py" candidate/coffee2 --matrix
python3 -B "$perf/phase_report.py" candidate/phase-report --compiler candidate/coffee2 --reports "$out"
python3 -B "$perf/source_owners.py" candidate/libcfjit.so "$out/source-owners.json" --reader candidate/phase-report
python3 -B "$perf/../../../prof/tests/check_trace.py" candidate/cfprof "$out/compiler.cftrace" "$out/lifecycle.cftrace"
bash "$perf/../build-lib.sh" candidate/coffee2 diagnostic --trace-load
python3 -B "$perf/load_trace.py" candidate/coffee2 diagnostic/libcfjit.so "$out/indexed-load.cftrace" --reader candidate/phase-report
