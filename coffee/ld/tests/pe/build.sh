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
"$cc" "${one[@]}" --stats --dll-crt=msvcrt -o "$out/full/one.dll" > "$out/full/one.log"
cmp "$out/one.dll" "$out/full/one.dll"

# The full modes each use a single CRT. The host
# will invoke answer(), including its allocation, copy and destruction.
"$cc" "${one[@]}" --dll-crt=ucrtbase -o "$out/selected.dll"
grep -aFq 'msvcrt.dll' "$out/one.dll"
grep -aFq 'ucrtbase.dll' "$out/selected.dll"
if grep -aFq 'msvcrt.dll' "$out/selected.dll" || grep -aFq 'ucrtbase.dll' "$out/one.dll"; then
    echo 'both CRTs imported by a DLL' >&2
    exit 1
fi

"$cc" "${one[@]}" --dll-crt=ucrt-heap -o "$out/split.dll"
grep -aFq 'msvcrt.dll' "$out/split.dll"
grep -aFq 'ucrtbase.dll' "$out/split.dll"

# A duplicated string would be allocated by the wrong CRT. Ensure both
# opt-in modes reject the resolved name, including its leading underscore.
printf 'from libc import strdup, free of c\nc def duplicate() -> void: free(strdup("test"))\n' > "$out/crt.cf"
"$cc" "$out/crt.cf" "${args[@]}" --shared -o "$out/default.dll"
for mode in ucrtbase ucrt-heap; do
    if "$cc" "$out/crt.cf" "${args[@]}" --shared --dll-crt="$mode" -o "$out/reject.dll" > "$out/reject.log"; then
        echo "$mode silently accepted an unsupported CRT import" >&2
        exit 1
    fi
    grep -Fq "unsupported --dll-crt=$mode import '_strdup'" "$out/reject.log"
done
if "$cc" "$src/provider.cf" "${args[@]}" --emit-obj --dll-crt=msvcrt -o "$out/reject.obj"; then
    echo 'DLL CRT selection accepted outside a shared build' >&2
    exit 1
fi

reject_dll() {
    if "$cc" "$src/lifecycle.cf" -I "$src" "${args[@]}" --shared "$@" -o "$out/invalid.dll"; then
        echo "unexpected success with $*" >&2
        exit 1
    fi
}
reject_dll --dll-crt=
reject_dll --dll-crt=ucrt
reject_dll --dll-crt=msvcrt --dll-crt=ucrtbase
reject_dll --dll-crt=ucrtbase --dll-crt=ucrtbase
reject_dll --dll-entry=answer
reject_dll --dll-entry=missing
reject_dll --dll-entry=DllMain --dll-entry=DllMain
reject_dll --dll-def="$src/lifecycle.def"  # mismatched LIBRARY basename
for exports in 'answer @0' 'answer @65536' 'answer @1 DATA' 'unknown @1' 'invoke @5' 'DllMain @1' \
               $'answer @1\nanswer @2' $'observe @1\nanswer @1'; do
    printf 'EXPORTS\r\n%s\r\n' "$exports" > "$out/invalid.def"
    reject_dll --dll-entry=DllMain --dll-def="$out/invalid.def"
done
