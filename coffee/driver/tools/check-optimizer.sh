#!/usr/bin/env bash
# Linux x86-64 host with AArch64 and RV64 user-mode QEMU.
set -euo pipefail
cc=${1:?pass a Linux coffee2 executable}
out=${2:?pass a work directory}
mkdir -p -- "$out"
export TMPDIR="$out" TMP="$out" TEMP="$out"
src=coffee/ir/tests/portable
for opt in 0 1; do
   d="$out/$opt"
   mkdir -p "$d"
   c=( "$cc" -j 1 --verify "-O$opt" )
   for kind in signed unsigned release; do
      "${c[@]}" "$src/${kind}_fields.cf" --emit-lib -o "$d/${kind}_fields.cflib"
      "${c[@]}" -c "$d/${kind}_fields.cflib" -o "$d/${kind}_fields.cfc"
   done
   for a in x86_64 aarch64 riscv64; do
      runner=()
      case $a in
         x86_64) extra=(x86_cmp_dword_run x86_cmp_narrow_run x86_mem_cmp_run);;
         aarch64) runner=(qemu-aarch64); extra=(a64_narrow_run a64_bool_branch_run a64_shift_run);;
         riscv64) runner=(qemu-riscv64); extra=(rv_zero rv_cmp_imm rv_signed_boundary);;
      esac
      for kind in signed unsigned release; do
         "${c[@]}" "$src/client/${kind}_client.cf" -I "$d/${kind}_fields.cflib" --static --target="$a-linux" -o "$d/$kind-$a"
         rc=0; "${runner[@]}" "$d/$kind-$a" || rc=$?; test "$rc" = 42
      done
      for test in joint_pipeline combined_ownership drop_pipeline "${extra[@]}"; do
         "${c[@]}" coffee/ir/tests/test_$test.cf --target="$a-linux" -o "$d/$test-$a"
         "${runner[@]}" "$d/$test-$a"
      done
      echo "PASS $a -O$opt i32/u32 fields, release bindings, generics, ownership and ${extra[*]}"
   done
done
