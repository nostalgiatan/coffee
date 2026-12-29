#!/usr/bin/env bash
# Ship sources only. Local Cargo targets and Python caches never enter the SDK.
set -euo pipefail
src=$(cd "$(dirname "$0")/../bindings" && pwd)
dest=${1:?SDK root}/bindings
mkdir -p "$dest/python" "$dest/rust/src" "$dest/js"
cp "$src/js/"{cfjit.mjs,cfjit.d.ts,cfjit_client.mjs,cfjit_client.d.mts,README.md} "$dest/js/"
# TypeScript resolves a direct .mjs import via .d.mts in NodeNext mode.
cp "$src/js/cfjit.d.ts" "$dest/js/cfjit.d.mts"
cp "$src/python/"{cfjit.py,cfjit_client.py,README.md} "$dest/python/"
cp "$src/rust/"{Cargo.toml,Cargo.lock,build.rs,generate.py,README.md} "$dest/rust/"
cp -R "$src/rust/src/." "$dest/rust/src/"
