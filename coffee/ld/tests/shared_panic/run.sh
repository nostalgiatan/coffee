# From the repository root, pass a rebuilt coffee2 and a fresh output directory.
set -eu
cc=$1
out=$2
d=coffee/ld/tests/shared_panic
mkdir -p "$out"
cp "$d/prices.cf" "$out/prices.cf"
for ((i=1; i<=24; i++)); do
    echo "c def pack_price_$i(total: int) -> int: return unit_price(total, $i)" >>"$out/prices.cf"
done
for cpu in x86_64 aarch64 riscv64; do
    "$cc" "$out/prices.cf" --target="$cpu-linux" --shared --verify -j 1 -o "$out/lib$cpu.so"
done
"$cc" "$d/check.cf" -I coffee/ld/src -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src --verify -j 1 -o "$out/check"
"$cc" "$d/client.cf" --no-cc --verify -j 1 -o "$out/client"
cd "$out"
./check
cp "lib$(uname -m).so" libprices.so
status=0
./client 2>panic.log || status=$?
test "$status" -eq 1
printf 'invalid item count' >expected
cmp expected panic.log
