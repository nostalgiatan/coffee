#!/usr/bin/env bash
# From the root of a trusted checkout, compare committed revisions only.
set -euo pipefail
[[ $(uname -sm) == "Linux x86_64" ]]
out=$(realpath -m "${1:?output directory}")
round=${2:-1}
[[ $round == 1 || $round == 2 ]]
mkdir "$out"
root=$PWD
jit=$root/coffee/jit
perf=$jit/tools/perf
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
unset CFJIT_LIB_DIR_X86_64_UNKNOWN_LINUX_GNU
cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
{ uname -a; lscpu; rustc -Vv; cc --version; python3 -V; echo "CPU $cpu"; } > "$out/environment.txt"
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
build intermediate d002131f63fff094855a3f39b201166a10237234
build previous 6c64d5f2be826985a7db4f351345e153b9a61f5e
if [[ $round == 1 ]]; then build original cff8eb5d343df05d04224d18762e38081b4a6dd2; fi
export PATH="$work/candidate:$PATH"
(cd coffee/ir && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_image_padding.cf tests/test_cflib_names.cf)
(cd coffee/jit && tea test --compiler "$work/candidate/coffee2" -j 1 tests/test_embed.cf tests/test_embed_names.cf tests/test_embed_registration.cf)
bash "$jit/tools/test-bindings.sh"
cd "$work"
coffee2 "$jit/tests/isolated/sample.cf" -j 1 --verify --emit-lib=runtime -o sample.cflib
coffee2 "$jit/tests/win64/first.cf" -I "$jit/tests/win64" -j 1 --verify --emit-lib=runtime -o first.cflib
sha256sum *.cflib > "$out/modules.sha256"
cc -std=c11 -O2 -Wall -Wextra -Werror "$jit/tools/bench-lifecycle.c" -pthread -ldl -o lifecycle
cc -std=c11 -O2 -Wall -Wextra -Werror -I "$jit/include" "$jit/tests/embed_reload.c" -ldl -o reload
taskset -c "$cpu" python3 -B "$perf/measure.py" "$out" "$round" "$jit/tests/isolated/sample.cf"
sha256sum --check "$out/modules.sha256"
