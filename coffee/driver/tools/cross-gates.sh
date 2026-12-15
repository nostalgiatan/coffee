#!/bin/sh
# The gates under qemu-user include the scalar targets below. LLD is used only
# as an independent consumer of their ET_REL objects. The ported cases run on
# riscv64, rva22, rva23 and aarch64, inside the sandbox of a `cfjit` built for the target, and the
# compiler built for riscv64 and aarch64 compiles itself to the same bytes.
# usage: cross-gates.sh <dir with coffee2> [work dir]
set -eu
W=$(cd "$1" && pwd)
T=${2:-$W/cross}
mkdir -p "$T"
T=$(cd "$T" && pwd)
export TMPDIR="$T" TMP="$T" TEMP="$T"
cd "$(dirname "$0")/../.."
I="-I driver/src -I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src -I rt/src"
J="-I jit/src -I driver/src -I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src"
echo "== shared ELF under QEMU"
"$W/coffee2" ld/tests/test_shared_cross.cf $I -I ld/kit -j 1 --verify -o "$T/test_shared_cross"
(
  cd "$T"
  export PATH="$W:$PATH"
  for q in qemu-aarch64 qemu-riscv64; do
    command -v "$q" >/dev/null || { echo "missing required emulator: $q" >&2; exit 1; }
  done
  ./test_shared_cross
)
echo "== scalar targets under QEMU"
"$W/coffee2" driver/tests/test_scalar_targets.cf $I -j 1 --verify --no-cc -o "$T/test_scalar_targets"
"$W/coffee2" driver/tests/test_scalar_objects.cf $I -j 1 --verify --no-cc -o "$T/test_scalar_objects"
"$W/coffee2" driver/tests/test_wide_literals.cf $I -j 1 --verify --no-cc -o "$T/test_wide_literals"
(
  cd "$T"
  export PATH="$W:$PATH"
  # The standalone test permits ELF-only checks when an emulator is missing.
  for q in qemu-loongarch64 qemu-ppc64le qemu-mips64el; do
    command -v "$q" >/dev/null || { echo "missing required emulator: $q" >&2; exit 1; }
  done
  command -v ld.lld >/dev/null || { echo "missing ld.lld for scalar object checks" >&2; exit 1; }
  ./test_scalar_targets
  ./test_scalar_objects
  ./test_wide_literals
)

bad=0
"$W/coffee2" ir/tools/cross_cases.cf -I driver/tools $I -j 1 --verify --no-cc -o "$T/cross_cases"
run_cases() {
  log=$1
  shift
  if "$T/cross_cases" "$W/coffee2" --expect=191 -j 1 "$@" > "$log" 2>&1; then
    tail -3 "$log"
  else
    cat "$log"
    bad=1
  fi
}
for t in riscv64-linux riscv64-linux-rva22 riscv64-linux-rva23 aarch64-linux; do
  echo "== cases $t"
  run_cases "$T/cases.$t" --target="$t"
done
# Keep one Tea project across both guests. The target in its input record
# must change even though the source and output path are identical.
if [ -x "$W/tea" ]; then
  mkdir -p "$T/guest/src"
  printf '[package]\nname = "guest"\n\n[build]\nmain = "src/main.cf"\n' > "$T/guest/coffee.toml"
  cat > "$T/guest/src/main.cf" <<'CF'
def main() -> int:
    when target.arch == "riscv64":
        return 42
    elif target.arch == "aarch64":
        return 41
    else:
        return 43
CF
fi
for t in riscv64 aarch64; do
  echo "== sandbox $t"
  "$W/coffee2" jit/src/main.cf $J --target=$t-linux --static -j 1 -o "$T/cfjit.$t"
  test "$(qemu-"$t" "$T/cfjit.$t" --print-target)" = "$t-linux"
  run_cases "$T/sbx.$t" --target="$t-linux" --sandbox="$T/cfjit.$t"
  if [ -x "$W/tea" ]; then
    want=42
    if [ "$t" = aarch64 ]; then want=41; fi
    got=0
    (cd "$T/guest" && "$W/tea" jit --compiler "$W/coffee2" --runner "qemu-$t" --jit "$T/cfjit.$t") || got=$?
    echo "tea jit $t auto-target returned $got (expected $want)"
    test "$got" = "$want" || bad=1
  fi
done
for t in riscv64:qemu-riscv64 aarch64:qemu-aarch64; do
  a=${t%%:*}; q=${t#*:}
  echo "== self-compile $a"
  "$W/coffee2" driver/src/main.cf $I --target=$a-linux --static -j 1 -o "$T/c2.$a"
  "$q" "$T/c2.$a" driver/src/main.cf $I --target=$a-linux --static -j 1 -o "$T/c2b.$a"
  cmp "$T/c2.$a" "$T/c2b.$a" || bad=1
  # Exercise the guest filesystem and publication path as well as codegen.
  # The first B must write an executable. The second B must reuse it.
  resident=$(mktemp -d "$T/resident-$a.XXXXXXXX")
  (
    cd "$resident"
    printf 'def main() -> int: return 36\n' > entry.cf
    printf BBQ | "$q" "$T/c2.$a" --session entry.cf --incremental cache \
      --function-units -j 1 --verify -o app >reply 2>diagnostics
    printf R00 | cmp - reply
    grep -q '^incremental: 1 compiled, 0 reused' diagnostics
    test "$(grep -c 'manifest hit' diagnostics)" = 1
    rc=0
    "$q" ./app || rc=$?
    test "$rc" = 36
  )
  echo "PASS $a compiler session, executable and cache hit"
  # Switching from a fixed-width guest to x86 must restore the x86
  # default unless --align explicitly requested a larger alignment.
  for alignment in default --align; do
    extra=""
    if [ "$alignment" = --align ]; then extra=--align; fi
    for format in --emit-obj --shared; do
      "$W/coffee2" $extra --target=x86_64-linux "$format" --pic --verify -j 1 \
        driver/tests/dynamic_elf/provider.cf -o "$T/ref-x86"
      "$q" "$T/c2.$a" $extra --target=x86_64-linux "$format" --pic --verify -j 1 \
        driver/tests/dynamic_elf/provider.cf -o "$T/guest-x86"
      cmp "$T/ref-x86" "$T/guest-x86"
    done
  done
  echo "PASS $a to x86-64 object and shared library alignment"
done
exit $bad
