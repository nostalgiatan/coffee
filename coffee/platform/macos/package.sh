#!/usr/bin/env bash
# On a Mac, package the portable-checks.sh objects for the current architecture.
# Usage: bash coffee/platform/macos/package.sh OBJECTS auto|vVERSION DIST
set -euo pipefail
[[ $# == 3 ]] || { echo "usage: $0 OBJECTS auto|vVERSION DIST" >&2; exit 2; }
case "$(uname -sm)" in
    'Darwin arm64') arch=arm64; cpu=aarch64 ;;
    'Darwin x86_64') arch=x86_64; cpu=x86_64 ;;
    *) echo 'A native macOS x86-64 or arm64 host is required' >&2; exit 2 ;;
esac
src=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$src/../../.." && pwd)
jit=$repo/coffee/jit
objects=$(cd "$1" && pwd)
mkdir -p "$3"
out=$(cd "$3" && pwd)
work=$(mktemp -d "$out/build.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work" COPYFILE_DISABLE=1
target=$cpu-macos

# The cross objects can be shared between CI stages. Do not package any
# files left by previous compiler tests or edit an input artifact in place.
mkdir "$work/mac" "$work/tea"
cp "$objects/mac/"{host.c,link.sh} "$objects/mac/coffee2-$cpu.o" "$objects/mac/cflsp-$cpu.o" "$work/mac/"
cp "$objects/tea/"{tea_host.c,link.sh} "$objects/tea/tea-$cpu.o" "$work/tea/"
sh "$work/mac/link.sh"
sh "$work/tea/link.sh"
cc2=$work/mac/coffee2
version=$("$cc2" --version)
version=${version#coffee2 }
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9._-]+)?$ ]]
[[ $2 == auto || $2 == "v$version" ]]
[[ $("$work/tea/tea" --version) == "tea $version" ]]
name=coffee-v$version-macos-$cpu
sdk=$work/$name
mkdir -p "$sdk/"{bin,lib,include,examples,library/std}
printf '%s\n' "$version" > "$sdk/VERSION"
printf '%s\n' "$target" > "$sdk/TARGET"
cp "$work/mac/"{coffee2,cflsp} "$work/tea/tea" "$sdk/bin/"
cp "$repo/"{LICENSE,NOTICE} "$src/sdk/"{README.md,smoke.sh} "$sdk/"
chmod +x "$sdk/smoke.sh"
cp -R "$repo/library/std/"{coffee.toml,src} "$sdk/library/std/"
cp -R "$objects/mac/cflsp-include" "$sdk/"
cp "$src/sdk/host.c" "$jit/tests/win64/plugin.cf" "$sdk/examples/"
cc -arch "$arch" "$objects/mac/tea-toolchain-$cpu.o" -lcurl -Wl,-stack_size,0x2000000 \
    -o "$sdk/bin/tea-toolchain"
bash "$jit/tools/install-bindings.sh" "$sdk"

# Compare compiler objects before the Apple linker adds UUID and signature
# metadata. The native compiler must reproduce its Linux-built Mach-O input.
source "$repo/coffee/platform/host-sources.sh"
mkdir "$work/compiler"
stage_host_driver "$work/compiler" "$repo/coffee/driver/src" "$src"
stage_host_ir "$work/ir" "$repo/coffee/ir/src" "$src"
inc=(-I "$src" -I "$work/ir")
for part in driver ir ld own types sema parser lexer; do
    inc+=(-I "$repo/coffee/$part/src")
done
emit=(--target="$target" --verify -j 1 --emit-obj)
"$cc2" "$work/compiler/main.cf" "${inc[@]}" "${emit[@]}" -o "$work/native.o"
cmp "$work/mac/coffee2-$cpu.o" "$work/native.o"
shasum -a 256 "$work/mac/coffee2-$cpu.o" "$work/native.o"

# Build the standalone linker with Darwin file I/O and libSystem argv.
# Keep its Coffee-generated ad hoc signature and verify a self-relink.
stage_host_ir "$work/cfld-ir" "$repo/coffee/ir/src" "$src/builtin"
(
    cd "$work"
    ldinc=(-I "$work/cfld-ir" -I "$repo/library" -I "$repo/library/std/src/platform/macos"
           -I "$repo/coffee/ld/src" -I "$repo/coffee/driver/src" -I "$repo/coffee/lexer/src")
    PATH='' "$cc2" "$src/sdk/cfld.cf" "${ldinc[@]}" "${emit[@]}" -o cfld.o
    PATH='' "$cc2" --target="$target" --link-objects cfld.o --no-cc -o "$sdk/bin/cfld"
    lipo "$sdk/bin/cfld" -verify_arch "$arch"
    codesign --verify --strict "$sdk/bin/cfld"
    PATH='' "$sdk/bin/cfld" cfld.o -o relinked
    cmp "$sdk/bin/cfld" relinked
    # Force path replacements at the exact lookup/open boundary, without timing loops.
    PATH='' "$cc2" "$src/sdk/test_cfld_io.cf" "${ldinc[@]}" "${emit[@]}" -o check-io.o
    PATH='' "$sdk/bin/cfld" check-io.o -o check-io
    printf original > io-source
    printf other > io-dest
    printf replacement > io-next
    PATH='' ./check-io
    [[ $(<io-output) == original && ! -x io-output && -x io-kept ]]
)

# Stage the loader beside the target-specific image gate. This CLI runs
# main(), whereas the library intentionally keeps main private.
mkdir "$work/cli"
cp "$jit/src/"{loader,embed_config}.cf "$jit/portable/macos/"{image_host.cf,darwin.cfc} "$work/cli/"
"$cc2" "$src/sdk/cfjit.cf" -I "$work/cli" -I "$jit/src" "${inc[@]}" "${emit[@]}" -o "$work/cli.o"
flags=(-arch "$arch" -O2 -std=c11 -Wall -Wextra -Werror)
stack=(-Wl,-stack_size,0x2000000)
cc "${flags[@]}" "$work/cli.o" "$src/host.c" "${stack[@]}" -o "$sdk/bin/cfjit"
"$cc2" "$src/sdk/cfprof.cf" -I "$repo/coffee/prof/src" -I "$repo/coffee/ir/src" -I "$repo/library" "${emit[@]}" -o "$work/prof.o"
cc "${flags[@]}" "-DCOFFEE_VERSION=\"$version\"" "$work/prof.o" "$src/sdk/cfprof.c" "${stack[@]}" -o "$sdk/bin/cfprof"
python3 -B "$repo/coffee/prof/tests/check_trace.py" "$sdk/bin/cfprof"

# Static and dynamic embedders get the same threaded portable core.
parts=("$objects/cfjit.$target.o")
for input in "$src/sdk/setup.c" "$jit/portable/io.c" "$jit/posix/jit_posix.c"; do
    obj=$work/$(basename "$input" .c).o
    cc "${flags[@]}" -pthread -I "$jit/include" -I "$jit/portable" -c "$input" -o "$obj"
    parts+=("$obj")
done
lib=$sdk/lib/libcfjit
ar rcs "$lib.a" "${parts[@]}"
# Coffee objects contain private callbacks for the C gates. A visibility
# attribute on a C declaration cannot hide their Mach-O definitions.
awk '$1 ~ /^cfjit_/ {print "_" $1}' "$jit/windows/cfjit.def" > "$work/public"
printf '%s\n' _cfjit_worker_setup _cfjit_portable_run >> "$work/public"
cc -arch "$arch" -dynamiclib -pthread -Wl,-install_name,@rpath/libcfjit.dylib \
    -Xlinker -exported_symbols_list -Xlinker "$work/public" "${parts[@]}" -o "$lib.dylib"
otool -D "$lib.dylib" | grep -Fx '@rpath/libcfjit.dylib'
cp "$jit/include/cfjit.h" "$sdk/include/"
cp "$jit/portable/worker.h" "$sdk/include/cfjit_worker.h"
nm -gU "$lib.dylib" | awk '{sub(/^_/, "", $NF); print $NF}' > "$work/exports"
sed 's/^_//' "$work/public" | LC_ALL=C sort > "$work/expected"
LC_ALL=C sort "$work/exports" | diff -u "$work/expected" -
awk 'NR==FNR {symbols[$1]=1; next}
     $1=="c" && $2=="def" {fn=$3; sub(/[(].*/, "", fn); if (fn in symbols) print}' \
    "$work/exports" "$jit/include/cfjit.cfc" > "$sdk/include/cfjit.cfc"
awk '$1 ~ /^cfjit_/ {print $1}' "$jit/windows/cfjit.def" | while read -r name; do
    grep -Fxq "$name" "$work/exports" || { echo "missing public entry $name" >&2; exit 1; }
done
grep -q '^c def cfjit_owner_new(' "$sdk/include/cfjit.cfc"
host=("${flags[@]}" "${stack[@]}" -I "$sdk/include" "$sdk/examples/host.c" -pthread)
cc "${host[@]}" "$lib.a" -o "$work/static-host"
cc "${host[@]}" "$lib.dylib" -Wl,-rpath,@loader_path/../lib -o "$sdk/examples/host"
"$cc2" "$sdk/examples/plugin.cf" --emit-lib=runtime -j 1 --verify -o "$work/plugin.cflib"
[[ $("$work/static-host" "$work/plugin.cflib") == 42 ]]

# Ensure valid ad hoc signatures on both Intel and Apple silicon.
for binary in "$sdk/bin/"{coffee2,tea,tea-toolchain,cflsp,cfjit,cfprof} "$lib.dylib" "$sdk/examples/host"; do
    [[ $(lipo -archs "$binary" | sed 's/[[:space:]]*$//') == "$arch" ]]
    codesign --force -s - "$binary"
    codesign --verify --strict "$binary"
done
tar -C "$work" -czf "$work/$name.tar.gz" "$name"
mkdir "$work/unpacked kit"
tar -C "$work/unpacked kit" -xzf "$work/$name.tar.gz"
cd "$work/unpacked kit"
cmp "$repo/LICENSE" "$name/LICENSE"
cmp "$repo/NOTICE" "$name/NOTICE"
bash "$name/smoke.sh"
python3 -B "$repo/coffee/driver/tests/sdk/javascript.py" "$name" --files-only
cd "$work"
shasum -a 256 "$name.tar.gz" > "$name.tar.gz.sha256"
mv "$name.tar.gz" "$name.tar.gz.sha256" "$out/"
