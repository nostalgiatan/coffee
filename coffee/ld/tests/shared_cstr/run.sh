# From the repository root, pass the rebuilt compiler and a fresh directory.
set -eu
cc=$1
out=$2
d=coffee/ld/tests/shared_cstr
mkdir -p "$out"
"$cc" "$d/provider.cf" --shared --verify -j 1 -o "$out/libcstr.so"
cp "$d/client.cf" "$d/cstr.cfc" "$out/"
"$cc" "$out/client.cf" --no-cc --verify -j 1 -o "$out/client"
"$out/client"
if "$cc" "$d/rejected.cf" --shared --verify -j 1 -o "$out/librejected.so" >"$out/rejected.log" 2>&1; then
    exit 1
fi
grep -F 'shared library cannot import getenv' "$out/rejected.log"
