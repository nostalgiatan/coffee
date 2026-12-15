#!/usr/bin/env bash
# Invoke from the repository root with a full compiler. No import library.
set -euo pipefail
cc=${1:?pass the compiler}
out=${2:?pass a private output directory}
target=${3:?pass the Windows target}
mkdir -p "$out"
args=(-j 1 --verify --target="$target")
"$cc" coffee/driver/tests/portable/host.cf --emit-lib -j 1 --verify -o "$out/adjust.cflib"
"$cc" "$out/adjust.cflib" "${args[@]}" --shared -o "$out/adjust.dll"
"$cc" coffee/ld/tests/pe/provider.cf "${args[@]}" --shared -o "$out/state.dll"
"$cc" coffee/ld/tests/pe/client.cf "${args[@]}" -I coffee/platform/windows --no-cc -o "$out/pe-client.exe"
