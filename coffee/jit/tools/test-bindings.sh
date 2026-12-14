#!/usr/bin/env bash
# Run after tests/test_embed.cf. Use its exact binaries and modules in both
# bindings, without adding Rust or Python to the Coffee build.
set -euo pipefail
jit=$(cd "$(dirname "$0")/.." && pwd)
fixture="$jit/target/test/test_embed"
if [[ ! -f "$fixture/status" || $(<"$fixture/status") != 0 ]]; then
    echo "Run tea test -j 1 tests/test_embed.cf from coffee/jit first." >&2
    exit 1
fi
export CFJIT_LIB_DIR="$fixture/lib" CFJIT_BIN="$fixture/cfjit"
export CFJIT_SAMPLE="$fixture/sample.cflib" CFJIT_PLUGIN="$fixture/plugin.cflib"
export CFJIT_IMPORT="$fixture/ema1.cflib"
work=$(mktemp -d "$jit/target/bindings.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
export CARGO_TARGET_DIR="$work/cargo"
python3 -B "$jit/bindings/python/test_cfjit.py" -v
cargo test --offline --locked -j 1 --manifest-path "$jit/bindings/rust/Cargo.toml"
