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
src=coffee/ld/tests/pe
"$cc" "$src/lifecycle.cf" "${args[@]}" --shared --coff-order=source \
    --dll-entry=DllMain --dll-def="$src/lifecycle.def" -o "$out/lifecycle.dll"

reject_dll() {
    if "$cc" "$src/lifecycle.cf" "${args[@]}" --shared "$@" -o "$out/invalid.dll"; then
        echo "unexpected success with $*" >&2
        exit 1
    fi
}
reject_dll --dll-entry=answer
reject_dll --dll-entry=missing
reject_dll --dll-entry=DllMain --dll-entry=DllMain
reject_dll --dll-def="$src/lifecycle.def"  # mismatched LIBRARY basename
for exports in 'answer @0' 'answer @65536' 'answer @1 DATA' 'unknown @1' 'DllMain @1' \
               $'answer @1\nanswer @2' $'observe @1\nanswer @1'; do
    printf 'EXPORTS\r\n%s\r\n' "$exports" > "$out/invalid.def"
    reject_dll --dll-entry=DllMain --dll-def="$out/invalid.def"
done
