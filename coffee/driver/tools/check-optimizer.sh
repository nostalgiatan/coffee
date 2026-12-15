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
   "${c[@]}" "$src/signed_fields.cf" --emit-lib -o "$d/signed_fields.cflib"
   "${c[@]}" -c "$d/signed_fields.cflib" -o "$d/signed_fields.cfc"
   for a in x86_64 aarch64 riscv64; do
      runner=()
      case $a in x86_64) extra=x86_cmp_dword_run;; aarch64) runner=(qemu-aarch64); extra=a64_narrow_run;; riscv64) runner=(qemu-riscv64);extra=rv_zero;;esac
      "${c[@]}" "$src/client/signed_client.cf" -I "$d/signed_fields.cflib" --static --target="$a-linux" -o "$d/client-$a"
      rc=0; "${runner[@]}" "$d/client-$a" || rc=$?; test "$rc" = 42
      for test in joint_pipeline "$extra";do
         "${c[@]}" coffee/ir/tests/test_$test.cf --target="$a-linux" -o "$d/$test-$a"
         "${runner[@]}" "$d/$test-$a"
      done
      echo "PASS $a -O$opt signed fields + borrowed generic, joint pipeline and $extra"
   done
done
