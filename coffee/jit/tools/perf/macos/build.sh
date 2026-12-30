#!/usr/bin/env bash
# Run at the root of a full Coffee checkout on x86-64 Linux.
set -euo pipefail
out=${1:?fresh absolute output directory}
[[ $out = /* && $(uname -sm) == "Linux x86_64" ]]
mkdir "$out"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
perf=$PWD/coffee/jit/tools/perf
build() {
    local name=$1 rev=$2 src=$work/$1 bin=$work/$1/bin
    mkdir -p "$src"
    git archive "$rev" coffee library | tar -xf - -C "$src"
    bash "$src/coffee/driver/tools/build-from-seed.sh" "$bin"
    cmp "$bin/seed" "$bin/coffee2"
    cmp "$bin/committed-aarch64" "$bin/seed-aarch64"
    for cpu in x86_64 aarch64; do
        local target=$cpu-macos dir=$out/$cpu/$name
        mkdir -p "$dir"
        git rev-parse "$rev^{commit}" > "$dir/revision"
        (cd "$bin" && sha256sum coffee2 > "$dir/compiler.sha256")
        local diagnostic=0
        if [[ $name == candidate ]]; then diagnostic=1; fi
        CFJIT_DIAGNOSTIC_LOAD=$diagnostic bash "$src/coffee/jit/portable/build.sh" "$bin/coffee2" "$dir" "$target"
        for input in "$perf/kernels/work.cf" "$perf/cold.cf"; do
            local stem
            stem=$(basename "$input" .cf)
            local flags=("$input" --target="$target" -j 1 -O3 --verify)
            "$bin/coffee2" "${flags[@]}" --emit-obj -o "$dir/$stem.o"
            "$bin/coffee2" "${flags[@]}" --emit-lib=runtime -o "$dir/$stem.cflib"
        done
        # Link each side against its own scheduler and platform gate.
        mkdir -p "$dir/native" "$dir/posix"
        cp "$src/coffee/jit/native/"*.h "$dir/native/"
        cp "$src/coffee/jit/posix/jit_posix.c" "$dir/posix/"
        python3 -B "$perf/sparse.py" "$bin/coffee2" "$dir" --prepare "$target"
        python3 -B "$perf/demand.py" "$bin/coffee2" "$dir" --prepare "$target"
        client=http_pool_client
        cp "$perf/../../../../library/std/tools/$client.cf" "$src/pool-probe.cf"
        (cd "$src" && "$bin/coffee2" pool-probe.cf -I library -j 1 --verify --no-cc --target="$target" -o "$dir/pool-client")
        "$bin/coffee2" "$perf/contention.cf" --target="$target" -j 1 -O1 --verify --emit-lib=runtime -o "$dir/contention.cflib"
        "$bin/coffee2" "$perf/scope_abi.cf" --target="$target" -j 1 -O1 --verify --emit-lib=runtime -o "$dir/scope_abi.cflib"
        if [[ $name == candidate ]]; then
            "$bin/coffee2" library/std/tools/web_probe.cf -I library -I library/std/src/platform/macos --target="$target" -j 1 --verify --emit-obj -o "$dir/web.o"
            python3 -B "$perf/../hybrid/check.py" "$bin/coffee2" "$dir" --prepare "$target"
            python3 -B "$perf/managed.py" "$bin/coffee2" "$dir" --prepare "$target"
            # Build the reader like the web probe. Link libSystem on the native runner.
            "$bin/coffee2" coffee/prof/src/trace_main.cf -I coffee/prof/src -I coffee/ir/src -I library \
                --target="$target" -j 1 --verify --emit-obj --time=trace -o "$dir/phase-report.o" > "$dir/phase-report.cftrace"
            grep -q '^CFTRACE' "$dir/phase-report.cftrace"
            python3 -B "$perf/../../../tea/tools/check_libtea.py" "$bin/coffee2" --matrix --target="$target" --output="$dir/tea"
        fi
        local profile_flags=("$perf/cold.cf" --target="$target" -j 1 -O1 --verify)
        "$bin/coffee2" "${profile_flags[@]}" --emit-lib -o "$dir/profile-portable.cflib"
        "$bin/coffee2" "${profile_flags[@]}" --emit-lib=runtime -o "$dir/profile-runtime.cflib"
        (cd "$dir" && sha256sum revision compiler.sha256 pool-client *.o *.cflib native/*.h posix/*.c > SHA256SUMS)
        if [[ $name == candidate ]]; then
            (cd "$dir" && sha256sum phase-report.cftrace hybrid_imports.h hybrid_imports.json tea/*/libtea.dylib >> SHA256SUMS)
            for image in "$dir"/*.cflib; do
                "$bin/coffee2" --check-lib "$image" --target="$target"
            done
        fi
    done
}
build previous "${2:-c817d1fac5b600de22b1cc42fcb0e20e8fe166be}"
build candidate HEAD
