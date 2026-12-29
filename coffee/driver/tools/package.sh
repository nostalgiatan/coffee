#!/bin/sh
# Builds the release archive of one target from a work dir that has the native `coffee2` (see build-from-seed.sh).
# usage: package.sh <work dir> <version> <target> <out dir>
#   target: x86_64-linux (the native tools), riscv64-linux, riscv64-linux-rva23, aarch64-linux (cross compiled, static)
# The archive holds bin/{coffee2,tea,tea-toolchain,cflsp,cfjit,cfprof,cfld}, library/ and bilingual README, GUIDE and SYNTAX files.
set -eu
W=$(cd "$1" && pwd)
V=$2
T=$3
# release.yml passes a path relative to the caller, before cd into coffee/.
O=${4:?output directory required}
case "$O" in /*) ;; *) O="$PWD/$O" ;; esac
embed=${5:-}
cd "$(dirname "$0")/../.."
R=$(cd .. && pwd)
INC="-I driver/src -I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src"
P="coffee-$V-${T%%-rva*}"
case "$T" in *rva23) P="coffee-$V-linux-riscv64-rva23";; riscv64-linux) P="coffee-$V-linux-riscv64";; aarch64-linux) P="coffee-$V-linux-aarch64";; x86_64-linux) P="coffee-$V-linux-x86_64";; esac
D="$O/$P"
rm -rf "$D"
mkdir -p "$D/bin"
version=$("$W/coffee2" --version)
printf '%s\n' "${version#coffee2 }" > "$D/VERSION"
printf '%s\n' "$T" > "$D/TARGET"
# Both RV64 packages have target.arch == "riscv64". Keep the archive
# profile in the manager itself, including copies installed as launchers.
manager_feature=
if [ "$T" = riscv64-linux-rva23 ]; then
  manager_feature=--features=tea.rva23
fi
"$W/coffee2" tea/toolchain/main.cf -I ../library -I ../library/std/src/platform/linux -I rt/src \
  --target="$T" ${manager_feature:+"$manager_feature"} --static -j 1 --verify -o "$D/bin/tea-toolchain"
# Keep the offline manager static. Append the independently linked online
# client to the verified executable so launchers can copy it as one file.
# The linker finds cross glibc in /usr/<cpu>-linux-gnu/lib, never in PATH.
"$W/coffee2" tea/toolchain/https_linux.cf -I ../library -I ../library/std/src/platform/linux \
  --target="$T" --no-cc -j 1 --verify -o "$D/tea-https"
bytes=$(wc -c < "$D/tea-https")
test "$bytes" -gt 0 && test "$bytes" -le 99999999 || exit 1
cat "$D/tea-https" >> "$D/bin/tea-toolchain"
printf '%08dTEAHTTPS' "$bytes" >> "$D/bin/tea-toolchain"
rm "$D/tea-https"
if [ "$T" = x86_64-linux ]; then
  for t in coffee2 tea cflsp cfjit cfprof; do cp "$W/$t" "$D/bin/"; done
  "$W/coffee2" ld/src/main.cf -I ld/src $INC -I rt/src --static -o "$D/bin/cfld"
else
  "$W/coffee2" driver/src/main.cf $INC -I rt/src --target=$T --static -o "$D/bin/coffee2"
  "$W/coffee2" tea/src/main.cf -I tea/src -I ../library $INC -I rt/src --target=$T --static -o "$D/bin/tea"
  "$W/coffee2" lsp/src/main.cf -I lsp/src -I tea/src -I ../library $INC -I rt/src --target=$T --static -o "$D/bin/cflsp"
  "$W/coffee2" jit/src/main.cf -I jit/src $INC --target=$T --static -o "$D/bin/cfjit"
  "$W/coffee2" prof/src/main.cf -I prof/src $INC --target=$T --static -o "$D/bin/cfprof"
  "$W/coffee2" ld/src/main.cf -I ld/src $INC -I rt/src --target=$T --static -o "$D/bin/cfld"
fi
if [ -n "$embed" ]; then
  case "$T" in
    x86_64-linux|aarch64-linux) ;;
    *) echo "unsupported embedding target $T" >&2; exit 2 ;;
  esac
  test "$(uname -m)-linux" = "$T"
  mkdir "$D/include" "$D/lib"
  cp "$embed/cfjit.h" "$embed/cfjit.cfc" "$D/include/"
  cp "$embed/libcfjit.so" "$embed/libcfjit.a" "$embed/cfjit.o" "$D/lib/"
  bash "$R/coffee/jit/tools/install-bindings.sh" "$D"
fi
# A local package may be built immediately after testing the standard
# library. Do not ship test executables, logs or nested build caches.
tar -C "$R" --exclude=target --exclude=.git -cf "$D/library.tar" library
tar -C "$D" -xf "$D/library.tar"
rm "$D/library.tar"
cp "$R/LICENSE" "$R/NOTICE" "$R/README.md" "$R/README.zh-CN.md" "$R/GUIDE.md" "$R/GUIDE.zh-CN.md" "$R/SYNTAX.md" "$R/SYNTAX.zh-CN.md" "$D/"
mkdir -p "$D/assets/brand"
cp "$R/assets/brand/coffee-icon.svg" "$D/assets/brand/"
tar -C "$O" -czf "$O/$P.tar.gz" "$P"
(cd "$O" && sha256sum "$P.tar.gz" > "$P.tar.gz.sha256")
echo "$O/$P.tar.gz"
