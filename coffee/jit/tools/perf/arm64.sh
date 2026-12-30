#!/usr/bin/env bash
# Native Linux AArch64 controls. The Linux x64 harness also contains x86-only probes.
set -euo pipefail
[[ $(uname -sm) == "Linux aarch64" ]]
out=${1:?output}
base=${2:?baseline}
round=${3:?round}
[[ $round == 1 || $round == 2 ]]
mkdir "$out"
perf=$PWD/coffee/jit/tools/perf
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
{ uname -a; lscpu; python3 -V; } > "$out/environment.txt"
for side in previous candidate; do
    ref=HEAD
    if [[ $side == previous ]]; then ref=$base; fi
    git rev-parse "$ref^{commit}" > "$out/$side.rev"
    src=$work/$side-src
    dst=$work/$side
    mkdir "$src"
    git archive "$ref" coffee library | tar -x -C "$src"
    bash "$src/coffee/driver/tools/build-from-seed.sh" "$dst"
    cmp "$dst/seed" "$dst/coffee2"
    bash "$src/coffee/jit/tools/build-lib.sh" "$dst/coffee2" "$dst"
    client=http_pool_client
    cp "$perf/../../../../library/std/tools/$client.cf" "$src/pool-probe.cf"
    (cd "$src" && "$dst/coffee2" pool-probe.cf -I library -j 1 --verify --static -o "$dst/pool-client")
    "$dst/coffee2" "$perf/contention.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$dst/contention.cflib"
    "$dst/coffee2" "$perf/scope_abi.cf" -j 1 -O1 --verify --emit-lib=runtime -o "$dst/scope_abi.cflib"
    "$dst/coffee2" --check-lib "$dst/contention.cflib" --target=aarch64-linux
    scope_direct=1
    cc -O2 -std=c11 -Wall -Wextra -Werror "-DCFJIT_PERF_DIRECT=$scope_direct" "$perf/scope.c" "$dst/libcfjit.a" -pthread -o "$dst/scope"
    (cd "$dst" && sha256sum coffee2 libcfjit.a libcfjit.so contention.cflib) > "$out/$side.sha256"
done
cd "$work"
python3 -B "$perf/../../tests/check_source.py" candidate/libcfjit.so
cmp previous/contention.cflib candidate/contention.cflib
order=(previous candidate)
if [[ $round == 2 ]]; then order=(candidate previous); fi
printf '%s\n' "${order[@]}" > "$out/demand-order.txt"
for side in "${order[@]}"; do
    "$side/scope" "$side/contention.cflib" "$out/$side-groups.csv" > "$out/$side-scope.csv"
    python3 -B "$perf/demand.py" "$side/coffee2" "$side/libcfjit.so" "$out/$side-demand.json"
done
python3 -B "$perf/callable.py" "$out/callable.csv" "$round"
python3 -B "$perf/churn.py" "$out/churn.csv" "$round" --compiler candidate/coffee2
python3 -B "$perf/arm-report.py" "$out" "$round"
python3 -B "$perf/../../../../library/std/tools/http_pool_peer.py" candidate/pool-client \
    --baseline previous/pool-client --round "$round" --output "$out/http-pool.csv"
web="$perf/../../../../library/std"
candidate/coffee2 "$web/tools/web_probe.cf" -I "$web/.." -I "$web/src/platform/linux" -j 1 --verify --no-cc -o candidate/web
python3 -B "$web/tools/web_peer.py" candidate/web "$out/web.csv" "$round"
python3 -B "$perf/../../../tea/tools/check_libtea.py" candidate/coffee2 --matrix
python3 -B "$perf/phase_report.py" candidate/phase-report --compiler candidate/coffee2 --reports "$out"
python3 -B "$perf/source_owners.py" candidate/libcfjit.so "$out/source-owners.json" --reader candidate/phase-report
bash "$perf/../build-lib.sh" candidate/coffee2 diagnostic --trace-load
python3 -B "$perf/load_trace.py" candidate/coffee2 diagnostic/libcfjit.so "$out/indexed-load.cftrace" --reader candidate/phase-report
python3 -B "$perf/../../../prof/tests/check_trace.py" candidate/cfprof "$out/compiler.cftrace" "$out/lifecycle.cftrace"
