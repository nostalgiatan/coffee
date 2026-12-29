#!/usr/bin/env bash
# Ship sources only. Local Cargo targets and Python caches never enter the SDK.
set -euo pipefail
src=$(cd "$(dirname "$0")/../bindings" && pwd)
dest=${1:?SDK root}/bindings
mkdir -p "$dest/python" "$dest/rust/src"
cp "$src/python/"{cfjit.py,README.md} "$dest/python/"
cp "$src/rust/"{Cargo.toml,Cargo.lock,build.rs,generate.py,README.md} "$dest/rust/"
cp -R "$src/rust/src/." "$dest/rust/src/"
