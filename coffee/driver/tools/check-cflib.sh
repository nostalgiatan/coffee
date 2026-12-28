#!/usr/bin/env bash
# Linux smoke test (file, readelf, sha256sum). Each run stays under WORK.
set -euo pipefail
if [[ $# != 2 || $1 != /* || -z $2 ]]; then
    echo "usage: $0 /absolute/path/to/tools WORK" >&2
    exit 2
fi
bin=$1
for tool in coffee2 tea cfjit; do
    [[ -x $bin/$tool && -f $bin/$tool ]] || { echo "missing $bin/$tool" >&2; exit 2; }
done
unset CDPATH
src=$(cd -- "$(dirname -- "$0")/../../../docs/architecture/examples/cflib" && pwd -P)
portable=$(cd -- "$(dirname -- "$0")/../tests/portable" && pwd -P)
mkdir -p -- "$2"
out=$(cd -- "$2" && pwd -P)
work=$(mktemp -d "$out/cflib.XXXXXXXX")
cd "$work"
export TMPDIR="$work" TMP="$work" TEMP="$work" LC_ALL=C
echo "cflib work: $work"
[[ $("$bin/cfjit" --print-target) == "$(uname -m)-linux" ]]
"$bin/cfjit" --help > usage.txt
grep -q -- '--print-target' usage.txt
flags=(-j 1 -O0 --verify)
worker=("$bin/cfjit" --worker --timeout-ms=5000)

check_client() {
    local rc=0
    readelf -lW "$1" > "$1.headers"
    if grep -Eq 'INTERP|DYNAMIC' "$1.headers"; then
        echo "expected a static client: $1" >&2
        exit 1
    fi
    "$1" || rc=$?
    [[ $rc == 42 ]] || { echo "$1 returned $rc, expected 42" >&2; exit 1; }
    echo "PASS $1 returned 42"
}

reject() {
    local expected=$1 output=$2 rc=0
    shift 2
    "$@" > "$output.log" 2>&1 || rc=$?
    if [[ $rc != "$expected" || -e $output || ! -s $output.log ]]; then
        cat "$output.log" >&2
        echo "expected exit $expected, a diagnostic and no $output (exit $rc, see $output.log)" >&2
        exit 1
    fi
    echo "PASS rejected $output (exit $rc)"
}

# Keep scale.cf and scale.cfc out of the client and library search paths.
mkdir producer consumer consumer/vendor lib broken
cp "$src/scale.cf" producer/
cp "$src/client.cf" consumer/
"$bin/coffee2" producer/scale.cf "${flags[@]}" --emit-lib -o lib/scale.cflib
"$bin/coffee2" consumer/client.cf "${flags[@]}" -I lib/scale.cflib --static -o direct
check_client ./direct

# Exercise both sides of Tea with the supplied compiler, without extra -I flags.
(
    cd producer
    printf '[package]\nname = "scale"\n[build]\nmain = "scale.cf"\n' > coffee.toml
    "$bin/tea" build --lib -j 1 -O0 --compiler "$bin/coffee2"
)
(
    cd consumer
    cp ../producer/target/build/scale.cflib vendor/
    cat > coffee.toml <<'TOML'
[package]
name = "client"
[build]
main = "client.cf"
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
TOML
    "$bin/tea" lock
    hash=$(sha256sum vendor/scale.cflib)
    grep -Fxq "${hash%% *} cflib vendor/scale.cflib" coffee.lock || {
        echo "wrong or missing .cflib digest in coffee.lock" >&2
        exit 1
    }
    "$bin/tea" build --locked -j 1 -O0 --compiler "$bin/coffee2"
    check_client ./target/build/client
)

"${worker[@]}" lib/scale.cflib scale i64 reply 11
printf 'i64 40\n' | cmp - reply
echo 'PASS cfjit scale(11) = 40'

# Emit each library from identical source, then retarget the original bytes.
check_target() {
    local target=$1 format=$2 kind
    mkdir "$target"
    "$bin/coffee2" producer/scale.cf "${flags[@]}" --target="$target" --emit-lib -o "$target/scale.cflib"
    cmp lib/scale.cflib "$target/scale.cflib"
    "$bin/coffee2" lib/scale.cflib "${flags[@]}" --target="$target" --emit-obj -o "$target/scale.o"

    kind=$(file -b "$target/scale.o")
    [[ $kind == "$format"* ]] || { echo "wrong object for $target: $kind" >&2; exit 1; }
    if [[ $target == *-linux ]]; then
        readelf -sW "$target/scale.o" > "$target/symbols"
        if ! awk '
            $4 == "FUNC" && $5 == "GLOBAL" && $7 != "UND" && $8 == "scale" {found=1}
            END {exit !found}
        ' "$target/symbols"; then
            echo "missing scale definition in $target/scale.o" >&2
            exit 1
        fi
    fi
    echo "PASS $target identical library and native object"
}
check_target x86_64-linux 'ELF 64-bit LSB relocatable, x86-64'
check_target aarch64-linux 'ELF 64-bit LSB relocatable, ARM aarch64'
check_target riscv64-linux 'ELF 64-bit LSB relocatable, UCB RISC-V'
check_target x86_64-windows 'x86-64 COFF object file'
check_target aarch64-macos 'Mach-O 64-bit arm64 object'

head -c 12 lib/scale.cflib > broken/scale.cflib
reject 1 broken/client "$bin/coffee2" consumer/client.cf "${flags[@]}" \
    -I broken/scale.cflib --static -o broken/client
reject 1 broken/scale.o "$bin/coffee2" broken/scale.cflib "${flags[@]}" --emit-obj -o broken/scale.o
reject 1 duplicate "$bin/coffee2" consumer/client.cf "${flags[@]}" \
    -I lib/scale.cflib -I consumer/vendor/scale.cflib --static -o duplicate
cp lib/scale.cflib lib/other.cflib
reject 1 collision "$bin/coffee2" consumer/client.cf "${flags[@]}" \
    -I lib/scale.cflib -I lib/other.cflib --static -o collision
reject 13 broken/reply "${worker[@]}" broken/scale.cflib scale i64 broken/reply 11
# The private helper is not an entry. The public entry still requires one argument.
reject 13 private.reply "${worker[@]}" lib/scale.cflib triple i64 private.reply 11
reject 12 wrong-arity.reply "${worker[@]}" lib/scale.cflib scale i64 wrong-arity.reply

# Change which symbols are referenced without changing the CLI. Keep the
# basename, paths and signatures fixed when the implementation changes.
cat >> producer/scale.cf <<'CF'

c def spare(x: int) -> int:
    if x < 0:
        return 0
    let total = 0
    for i in 0..x:
        total += i
    return total
CF
publish() {
    "$bin/coffee2" producer/scale.cf "${flags[@]}" --emit-lib -o lib/scale.cflib
}
incremental() {
    "$bin/coffee2" consumer/client.cf "${flags[@]}" --incremental obj --time \
        -I lib/scale.cflib --static -o incremental > build.log 2>&1 || { cat build.log; exit 1; }
    grep -Fq "$1" build.log || { cat build.log; exit 1; }
    local rc=0
    ./incremental || rc=$?
    [[ $rc == "$2" ]] || { echo "wrong incremental result $rc"; exit 1; }
}
publish
incremental '2/3 functions decoded' 42
incremental 'native cache hit' 42
records=(obj/*.cflobj)
[[ ${#records[@]} == 1 && -s ${records[0]} ]]
printf truncated > "${records[0]}"
incremental '2/3 functions decoded' 42
sed 's/+ 7/+ 8/' "$src/scale.cf" > changed
sed -n '/^c def spare/,$p' producer/scale.cf >> changed
cp changed producer/scale.cf
publish
incremental '2/3 functions decoded' 1
printf 'from scale import spare of c\n\ndef main() -> int:\n    return spare(10)\n' > consumer/client.cf
incremental '1/3 functions decoded' 45
echo 'PASS lazy roots, cached object, torn record, changed library and changed roots'

# The dynamic loader uses the existing C descriptor. The compiler and
# shared linker never invoke an external tool to produce the DSO.
mkdir shared
"$bin/coffee2" -c x86_64-linux/scale.cflib -o shared/scale.cfc
printf 'c def scale(p0: int) -> int:\n' | cmp - shared/scale.cfc
"$bin/coffee2" x86_64-linux/scale.cflib --shared --verify -o shared/libscale.so
readelf -d shared/libscale.so > dynamic.txt
if grep -q NEEDED dynamic.txt; then exit 1; fi
cp "$src/client.cf" shared-client.cf
"$bin/coffee2" shared-client.cf -I "$work/shared" --no-cc -o shared-client
rc=0
env -u LD_LIBRARY_PATH ./shared-client || rc=$?
[[ $rc == 42 ]]
echo 'PASS shared ELF client returned 42 without a C linker'

printf 'c def size(x: str) -> int:\n    return len(x)\n' > unsupported.cf
reject 1 strings.cflib "$bin/coffee2" unsupported.cf --emit-lib -o strings.cflib
printf 'c def chosen() -> int:\n    when target.os == "linux":\n        return 1\n    else:\n        return 2\n' > conditional.cf
reject 1 conditional.cflib "$bin/coffee2" conditional.cf --emit-lib -o conditional.cflib
for cpu in aarch64 riscv64; do
    so="shared/libscale-$cpu.so"
    "$bin/coffee2" lib/scale.cflib --shared --target="$cpu-linux" --verify -o "$so"
    readelf -h "$so" > shared-header
    grep -Eq 'Type: +DYN' shared-header
    if [[ $cpu == aarch64 ]]; then
        grep -Eq 'Machine: +AArch64' shared-header
    else
        grep -Eq 'Machine: +RISC-V' shared-header
    fi
    readelf -d "$so" > shared-needed
    if grep -q NEEDED shared-needed; then exit 1; fi
    echo "PASS $cpu shared ELF library with no external imports"
done
reject 1 unsupported.so "$bin/coffee2" lib/scale.cflib --shared --target=x86_64-freebsd -o unsupported.so

# Compile against the binary alone. The descriptor must preserve exclusive
# access even after the producer source is out of scope.
cat > producer/ops.cf <<'SRC'
c def update(x: &mut int, y: &int) -> int:
    *x = *x + *y
    return *x

c def allowed(b: bool, n: int) -> bool:
    return b and n > 0
SRC
"$bin/coffee2" producer/ops.cf --emit-lib --verify -o lib/ops.cflib
cat > consumer/borrow.cf <<'SRC'
from ops import update, allowed of c
def main() -> int:
    let x = 20
    let y = 22
    if allowed(True, y):
        update(&mut x, &y)
    return x
SRC
"$bin/coffee2" consumer/borrow.cf -I lib/ops.cflib --static -o borrow
check_client ./borrow
sed 's/, &y)/, \&x)/' consumer/borrow.cf > consumer/alias.cf
reject 1 alias "$bin/coffee2" consumer/alias.cf -I lib/ops.cflib --static -o alias
grep -q 'E401' alias.log
echo 'PASS typed calls and exclusive borrow checking from a binary dependency'

cat > producer/views.cf <<'SRC'
c def score(text: &str, xs: &[int], base: int) -> int:
    return base + len(text) + len(xs)
SRC
cat > consumer/views-client.cf <<'SRC'
from views import score of c

def visit(xs: [int]) -> int:
    let text = "café"
    return score(&text, &xs, 33)

def main() -> int:
    let a = [1, 2, 3, 4]
    return visit(a)
SRC
for opt in -O0 -O1; do
    "$bin/coffee2" producer/views.cf "$opt" --verify --emit-lib -o lib/views.cflib
    "$bin/coffee2" -c lib/views.cflib -o views.cfc
    printf 'c def score(p0: &str, p1: &[int], p2: int) -> int:\n' | cmp - views.cfc
    "$bin/coffee2" consumer/views-client.cf -I lib/views.cflib --static "$opt" --verify -o view-client
    check_client ./view-client
done
echo 'PASS read-only byte and element counts from binary views'

# Test both the direct descriptor and the sidecar used with a shared object.
# Each path transfers one result and releases the unselected input.
cp "$portable/owned.cf" consumer/owned.cf
cat > consumer/moved.cf <<'SRC'
from formatter import count of c
def main() -> int:
    let x = "co" + "ffee"
    count(x)
    return len(x)
SRC
cat > consumer/borrowed.cf <<'SRC'
from formatter import count of c
def f(x: str) -> int:
    return count(take x)
def main() -> int: return f("x")
SRC
for opt in -O0 -O1; do
    "$bin/coffee2" "$portable/formatter.cf" "$opt" --verify --emit-lib -o lib/formatter.cflib
    "$bin/coffee2" consumer/owned.cf -I lib/formatter.cflib --static "$opt" --verify -o owned
    check_client ./owned
done
"$bin/coffee2" -c lib/formatter.cflib -o shared/formatter.cfc
grep -Fx 'c def measured(take p0: str, p1: &mut int) -> str:' shared/formatter.cfc
"$bin/coffee2" lib/formatter.cflib --shared --verify -o shared/libformatter.so
"$bin/coffee2" consumer/owned.cf -I "$work/shared" --no-cc --verify -o owned-shared
rc=0
env -u LD_LIBRARY_PATH ./owned-shared || rc=$?
[[ $rc == 42 ]]
for kind in moved borrowed; do
    reject 1 "$kind" "$bin/coffee2" "consumer/$kind.cf" -I lib/formatter.cflib --static -o "$kind"
    grep -q E302 "$kind.log"
    reject 1 "$kind-shared" "$bin/coffee2" "consumer/$kind.cf" -I "$work/shared" --no-cc -o "$kind-shared"
    grep -q E302 "$kind-shared.log"
done
cat > consumer/pointer.cf <<'SRC'
from formatter import count of c
def main() -> int:
    let x = "co" + "ffee"
    return count(&x)
SRC
reject 1 pointer "$bin/coffee2" consumer/pointer.cf -I lib/formatter.cflib --static -o pointer
grep -q E100 pointer.log
printf 'c def free(n: int) -> int: return n\n' > producer/reserved.cf
reject 1 reserved.cflib "$bin/coffee2" producer/reserved.cf --emit-lib -o reserved.cflib
echo 'PASS string handoff, selective destruction and transfer diagnostics in static and shared clients'

# Reuse a class without its source, both as a static input and through
# the generated interface of a shared library. The unselected owner dies.
cp "$portable/box_client.cf" consumer/
for opt in -O0 -O1; do
    "$bin/coffee2" "$portable/boxes.cf" "$opt" --verify --emit-lib -o lib/boxes.cflib
    "$bin/coffee2" consumer/box_client.cf -I lib/boxes.cflib --static "$opt" --verify -o boxes
    check_client ./boxes
done
"$bin/coffee2" -c lib/boxes.cflib -o shared/boxes.cfc
grep -Fx 'c def choose(take p0: Box, take p1: Box) -> Box:' shared/boxes.cfc
"$bin/coffee2" lib/boxes.cflib --shared --verify -o shared/libboxes.so
"$bin/coffee2" consumer/box_client.cf -I "$work/shared" --no-cc --verify -o boxes-shared
rc=0
env -u LD_LIBRARY_PATH ./boxes-shared || rc=$?
[[ $rc == 42 ]]
cat > consumer/returned.cf <<'SRC'
from boxes import Box, finish of c
def main() -> int:
    let item = Box(x=1, title="tea", n=2)
    finish(item)
    return item.x
SRC
reject 1 returned "$bin/coffee2" consumer/returned.cf -I lib/boxes.cflib --static -o returned
grep -q E302 returned.log
reject 1 returned-shared "$bin/coffee2" consumer/returned.cf -I "$work/shared" --no-cc -o returned-shared
grep -q E302 returned-shared.log
cat > consumer/incompatible.cf <<'SRC'
from boxes import Box, finish of c
class Other:
    x: int
    title: str
    n: int
def main() -> int:
    let item = Other(x=1, title="tea", n=2)
    return finish(item)
SRC
reject 1 wrong-class "$bin/coffee2" consumer/incompatible.cf -I lib/boxes.cflib --static -o wrong-class
grep -q E100 wrong-class.log
cp lib/boxes.cflib lib/other.cflib
reject 1 collision "$bin/coffee2" consumer/box_client.cf -I lib/boxes.cflib -I lib/other.cflib --static -o collision
grep -q 'duplicate portable class' collision.log
echo 'PASS portable class layout, mutation, owner selection, destruction and nominal type checks'

# The provider declares its children after their parent. Keep the client
# separate so every nested layout must arrive through the binary index.
cp "$portable/parcel_client.cf" consumer/
for opt in -O0 -O1; do
    "$bin/coffee2" "$portable/parcels.cf" "$opt" --verify --emit-lib -o lib/parcels.cflib
    "$bin/coffee2" consumer/parcel_client.cf "$opt" -I lib/parcels.cflib --verify --static -o parcels
    check_client ./parcels
done
"$bin/coffee2" -c lib/parcels.cflib -o shared/parcels.cfc
"$bin/coffee2" lib/parcels.cflib --shared --verify -o shared/libparcels.so
"$bin/coffee2" consumer/parcel_client.cf -I "$work/shared" --verify --no-cc -o parcels-shared
rc=0
env -u LD_LIBRARY_PATH ./parcels-shared || rc=$?
[[ $rc == 42 ]]
sed 's/return consume(winner)/consume(winner)\n    return winner.item.data.count/' consumer/parcel_client.cf > consumer/parcel-moved.cf
reject 1 parcel-moved "$bin/coffee2" consumer/parcel-moved.cf -I lib/parcels.cflib --static -o parcel-moved
grep -q E302 parcel-moved.log
sed 's/p: \&mut Parcel/p: Parcel/' "$portable/parcels.cf" > producer/readonly.cf
reject 1 readonly.cflib "$bin/coffee2" producer/readonly.cf --emit-lib -o readonly.cflib
grep -q E303 readonly.cflib.log
echo 'PASS nested class layouts, read-only paths, mutation, move and recursive cleanup'

# Mixed-width fields cross nested object boundaries in both link modes.
for pair in switches:switch_client octets:octet_client; do
    name=${pair%:*}
    client=${pair#*:}
    cp "$portable/$client.cf" consumer/
    for opt in -O0 -O1; do
        "$bin/coffee2" "$portable/$name.cf" "$opt" --verify --emit-lib -o "lib/$name.cflib"
        "$bin/coffee2" "consumer/$client.cf" "$opt" -I "lib/$name.cflib" --verify --static -o "$name"
        check_client "./$name"
    done
    "$bin/coffee2" -c "lib/$name.cflib" -o "shared/$name.cfc"
    "$bin/coffee2" "lib/$name.cflib" --shared --verify -o "shared/lib$name.so"
    "$bin/coffee2" "consumer/$client.cf" -I "$work/shared" --verify --no-cc -o "$name-shared"
    rc=0
    env -u LD_LIBRARY_PATH "./$name-shared" || rc=$?
    [[ $rc == 42 ]]
done
sed 's/mut d: Device/d: Device/' "$portable/switches.cf" > producer/readonly-bool.cf
reject 1 readonly-bool.cflib "$bin/coffee2" producer/readonly-bool.cf --emit-lib -o readonly-bool.cflib
grep -q E303 readonly-bool.cflib.log
echo 'PASS mixed-width bool and u8 fields, nested offsets and read-only paths'
