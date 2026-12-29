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
   # This test imports the generator itself. Run it on the host alongside
   # the standalone target programs below.
   "${c[@]}" coffee/ir/tests/test_x86_indirect_abi.cf -I coffee/ir/src -I coffee/driver/src \
      -I coffee/lexer/src -I coffee/ld/src -I coffee/types/src -I coffee/parser/src -I coffee/sema/src -I coffee/own/src --static -o "$d/indirect-abi"
   "$d/indirect-abi"
   for kind in signed unsigned release frame; do
      "${c[@]}" "$src/${kind}_fields.cf" --emit-lib -o "$d/${kind}_fields.cflib"
      "${c[@]}" -c "$d/${kind}_fields.cflib" -o "$d/${kind}_fields.cfc"
   done
   for a in x86_64 aarch64 riscv64; do
      runner=()
      case $a in
         x86_64) extra=(x86_cmp_dword_run x86_cmp_narrow_run x86_mem_cmp_run x86_and_test_run x86_branch_flags_run x86_narrow_regs_run x86_scalar_store_run);;
         aarch64) runner=(qemu-aarch64); extra=(a64_narrow_run a64_bool_branch_run a64_shift_run a64_zero_store_run a64_divrem_run a64_aggregate_base_run a64_mask_run);;
         riscv64) runner=(qemu-riscv64); extra=(rv_zero rv_cmp_imm rv_signed_boundary rv_load_width rv_const_width rv_frame_addr rv_const_bin);;
      esac
      for kind in signed unsigned release frame; do
         "${c[@]}" "$src/client/${kind}_client.cf" -I "$d/${kind}_fields.cflib" -I library --static --target="$a-linux" -o "$d/$kind-$a"
         rc=0; "${runner[@]}" "$d/$kind-$a" || rc=$?; test "$rc" = 42
      done
      "${c[@]}" "$src/client/frame_alias_client.cf" -I "$d/frame_fields.cflib" -I library --static --target="$a-linux" -o "$d/alias-$a"
      rc=0; "${runner[@]}" "$d/alias-$a" || rc=$?; test "$rc" = 42
      for test in joint_pipeline combined_ownership drop_pipeline call_cleanup_pipeline borrow_pipeline component_pipeline snapshot_pipeline opt_cse_width_run "${extra[@]}"; do
         "${c[@]}" coffee/ir/tests/test_$test.cf --target="$a-linux" -o "$d/$test-$a"
         "${runner[@]}" "$d/$test-$a"
      done
      echo "PASS $a -O$opt i32/u32 fields, release bindings, suspended owners, generics, ownership and ${extra[*]}"
   done
done

# A warm frame may reuse the client after a body edit. Removing the
# provider hook changes cleanup but keeps the validated owning layout.
frame="$out/frame-edits"
mkdir -p "$frame"
client="$src/client/frame_client.cf"
input="$src/frame_fields.cf"
lib="$frame/frame_fields.cflib"
build_frame_client() {
   local expected=$1 step=$2 rc=0
   for cache in warm "fresh-$step"; do
      "$cc" "$client" --static -I library -I "$lib" --function-units \
         --incremental "$frame/$cache" --verify -j 1 -o "$frame/$cache.exe"
   done
   cmp "$frame/warm.exe" "$frame/fresh-$step.exe"
   "$frame/warm.exe" || rc=$?
   echo "frame $step exited $rc, expected $expected"
   test "$rc" = "$expected"
}
cp "$out/1/frame_fields.cflib" "$lib"
build_frame_client 42 original
sed 's/pair.first.code \* 10/pair.first.code * 11/' "$input" > "$frame/edit.cf"
"$cc" "$frame/edit.cf" --emit-lib --verify -j 1 -o "$lib"
build_frame_client 3 changed
cp "$out/1/frame_fields.cflib" "$lib"
build_frame_client 42 restored
sed '/    def __drop__(self):/,+1d; /c def cf_release_Ticket/d' "$input" > "$frame/plain.cf"
"$cc" "$frame/plain.cf" --emit-lib --verify -j 1 -o "$lib"
build_frame_client 43 plain
cp "$out/1/frame_fields.cflib" "$lib"
build_frame_client 42 rebound

mkdir -p "$frame/c-only"
cp "$out/1/frame_fields.cfc" "$frame/c-only/"
# A matching C declaration alone cannot prove an imported owner. Retain
# the warm cache and verify that the previous executable stays published.
if "$cc" "$client" --static -I library -I "$frame/c-only" --function-units \
      --incremental "$frame/warm" --verify -j 1 -o "$frame/warm.exe" > "$frame/reject.log" 2>&1; then
   exit 1
fi
test "$(grep -c 'parse error 17' "$frame/reject.log")" = 3
cmp "$frame/warm.exe" "$frame/fresh-rebound.exe"
echo 'PASS portable frame edits, plain owners and missing metadata'
