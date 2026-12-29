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
"$cc" "$src/lifecycle.cf" -I "$src" "${args[@]}" --shared --coff-order=source \
    --dll-entry=DllMain --dll-def="$src/lifecycle.def" -o "$out/lifecycle.dll"

# No loader callback. The comment names an omitted export. Check that
# the driver skips machine code while the full diagnostic path agrees.
printf 'EXPORTS\r\n\tanswer @7 ; internal_gate\r\n' > "$out/one.def"
mkdir -p "$out/full"
one=("$src/lifecycle.cf" -I "$src" "${args[@]}" --shared --dll-def="$out/one.def")
"$cc" "${one[@]}" --time -o "$out/one.dll" > "$out/one.log"
if [[ $target == x86_64-windows ]]; then
    grep -Eq 'DLL codegen: skipped [1-9][0-9]* of ' "$out/one.log"
fi
"$cc" "${one[@]}" --stats -o "$out/full/one.dll" > "$out/full/one.log"
cmp "$out/one.dll" "$out/full/one.dll"

reject_dll() {
    if "$cc" "$src/lifecycle.cf" -I "$src" "${args[@]}" --shared "$@" -o "$out/invalid.dll"; then
        echo "unexpected success with $*" >&2
        exit 1
    fi
}
reject_dll --dll-entry=answer
reject_dll --dll-entry=missing
reject_dll --dll-entry=DllMain --dll-entry=DllMain
reject_dll --dll-def="$src/lifecycle.def"  # mismatched LIBRARY basename
for exports in 'answer @0' 'answer @65536' 'answer @1 DATA' 'unknown @1' 'invoke @5' 'DllMain @1' \
               $'answer @1\nanswer @2' $'observe @1\nanswer @1'; do
    printf 'EXPORTS\r\n%s\r\n' "$exports" > "$out/invalid.def"
    reject_dll --dll-entry=DllMain --dll-def="$out/invalid.def"
done
