#!/usr/bin/env bash
# Link and run only the native architecture. No emulation or hardened runtime.
set -euo pipefail
objects=${1:?objects}
out=${2:?fresh output directory}
case "$3:$(uname -sm)" in
    "macos-26:Darwin arm64") cpu=aarch64 ;;
    "macos-15-intel:Darwin x86_64") cpu=x86_64 ;;
    *) echo "unexpected runner or architecture" >&2; exit 1 ;;
esac
os_major=$(sw_vers -productVersion | cut -d. -f1)
[[ "$3" == "macos-$os_major" || "$3" == "macos-$os_major-intel" ]] || { echo "runner label and OS disagree" >&2; exit 1; }
round=${4:?round}
[[ $round == 1 || $round == 2 ]]
mkdir "$out"
jit=$PWD/coffee/jit
perf=$jit/tools/perf
here=$perf/macos
arch=$(uname -m)
target=$cpu-macos
{ uname -smr; sw_vers; sysctl hw.model hw.ncpu hw.memsize hw.pagesize; clang --version; python3 -V; } > "$out/environment.txt"
cd "$objects/$cpu"
flags=(-arch "$arch" -O3 -std=c11 -Wall -Wextra -Werror -I "$jit/include" -I "$jit/portable")
stack=(-Wl,-stack_size,0x2000000)
clang "${flags[@]}" "$here/first.c" "${stack[@]}" -o first
clang "${flags[@]}" -dynamiclib "$perf/cold.c" -o cold-clang.dylib
clang "${flags[@]}" -c "$perf/kernels/reference.c" -o reference.o
for side in previous candidate; do
    (cd "$side" && shasum -a 256 -c SHA256SUMS)
    cp "$side/revision" "$out/$side.rev"
    cp "$side/SHA256SUMS" "$out/$side.sha256"
    cp "$side/compiler.sha256" "$out/$side-compiler.sha256"
    obj="$side/cfjit.$target.o"
    # Only the baseline can use the legacy ABI. A missing candidate export
    # must fail the host link even when all process symbols are absent.
    if [[ $side == previous ]]; then
        bash "$jit/portable/test-macos.sh" "$obj" "$side/first.$target.cflib" "$side/second.$target.cflib" "$side/posix/jit_posix.c"
    else
        cmp "$jit/posix/jit_posix.c" "$side/posix/jit_posix.c"
        bash "$jit/portable/test-macos.sh" "$obj" "$side/first.$target.cflib" "$side/second.$target.cflib"
    fi
    support=("$here/setup.c" "$jit/portable/io.c" "$side/posix/jit_posix.c" "$obj" -pthread)
    nm -g "$obj" > "$side/symbols"
    if ! grep -q ' _cfjit_materialize$' "$side/symbols"; then support+=(-DCFJIT_LEGACY_OBJECT); fi
    # Keep LC_ID_DYLIB independent of the checkout side. Each probe opens
    # the chosen file by explicit path in a separate process.
    clang "${flags[@]}" -dynamiclib -Wl,-install_name,@rpath/cold.dylib "$side/cold.o" -o "$side/cold.dylib"
    clang "${flags[@]}" -dynamiclib -Wl,-install_name,@rpath/libcfjit.dylib "${support[@]}" -o "$side/libcfjit.dylib"
    for lib in cold libcfjit; do
        otool -D "$side/$lib.dylib" | grep -Fx "@rpath/$lib.dylib"
    done
    clang "${flags[@]}" "${stack[@]}" "$here/kernels.c" "$side/work.o" reference.o \
        "${support[@]}" -o "$side/kernels"
    clang "${flags[@]}" "${stack[@]}" "$here/lifecycle.c" "${support[@]}" -o "$side/lifecycle"
    scope_direct=1
    clang "${flags[@]}" "${stack[@]}" "-DCFJIT_PERF_DIRECT=$scope_direct" "$perf/scope.c" "${support[@]}" -o "$side/scope"
    if [[ $side == candidate ]]; then
        python3 -B "$perf/../hybrid/check.py" "$side" "$side/libcfjit.dylib"
        python3 -B "$jit/tests/check_source.py" "$side/libcfjit.dylib"
        python3 -B "$perf/managed.py" "$side" "$side/libcfjit.dylib"
    fi
    shasum -a 256 "$side/"*.dylib "$side/kernels" "$side/lifecycle" >> "$out/native.sha256"
done
order=(previous candidate)
if [[ $round == 2 ]]; then order=(candidate previous); fi
cmp previous/contention.cflib candidate/contention.cflib
printf '%s\n' "${order[@]}" > "$out/demand-order.txt"
for side in "${order[@]}"; do
    "$side/scope" "$side/contention.cflib" "$out/$side-groups.csv" > "$out/$side-scope.csv"
    options=("$side" "$side/libcfjit.dylib" "$out/$side-sparse.csv")
    if [[ $side != candidate ]]; then options+=(--baseline); fi
    python3 -B "$perf/sparse.py" "${options[@]}"
    python3 -B "$perf/demand.py" "$side" "$side/libcfjit.dylib" "$out/$side-demand.json"
done
python3 -B "$here/measure.py" "$out" "$target" "$round"
python3 -B "$perf/callable.py" "$out/callable.csv" "$round"
python3 -B "$perf/churn.py" "$out/churn.csv" "$round"
chmod +x candidate/pool-client previous/pool-client
python3 -B "$perf/../../../../library/std/tools/http_pool_peer.py" candidate/pool-client \
    --baseline previous/pool-client --round "$round" --output "$out/http-pool.csv"
clang -arch "$arch" "${stack[@]}" candidate/web.o -lcurl -o candidate/web
python3 -B "$perf/../../../../library/std/tools/web_peer.py" candidate/web "$out/web.csv" "$round"
for mask in {1..127}; do
    python3 -B "$perf/../../../tea/tools/check_libtea.py" --probe "candidate/tea/$mask/libtea.dylib" "$mask"
done
clang -arch "$arch" "${stack[@]}" candidate/phase-report.o -o candidate/phase-report
python3 -B "$perf/phase_report.py" candidate/phase-report --reports "$out"
python3 -B "$perf/source_owners.py" candidate/libcfjit.dylib "$out/source-owners.json" --reader candidate/phase-report
# Run last so a shared allocator cannot affect the fresh-process measurements.
python3 -B "$perf/interleaved.py" "$out" "$round"
# A new process and a separately linked image keep clock reads out of the A/B samples.
clang "${flags[@]}" -dynamiclib "$here/setup.c" "$jit/portable/io.c" candidate/posix/jit_posix.c \
    "candidate/load-trace.$target.o" -pthread -o candidate/load-trace.dylib
python3 -B "$perf/load_trace.py" candidate candidate/load-trace.dylib \
    "$out/indexed-load.cftrace" --reader candidate/phase-report --prepared
