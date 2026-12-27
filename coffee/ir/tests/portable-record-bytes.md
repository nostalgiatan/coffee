# Portable CFL2 class byte fields

Run [the Coffee regression](test_portable_record_bytes.cf) to check mixed layouts,
cleanup of nested owners, all 254 class IDs, field 31, declaration recovery and
malformed input. Use the usual IR test includes and `-j 1 --verify`.

## Encoding and validation

Records with [signed](portable-record-i32.md) or [unsigned](portable-record-u32.md)
32-bit fields use a prefix before the count. Their maps follow the byte maps.

The low six bits of the record count byte encode a count of 1 to 32 fields. Bit 7 adds
the existing `bool` bitmap. Bit 6 adds a `u8` bitmap. Emit the present
bitmaps in that order, each little-endian and exactly `ceil(n / 8)` bytes.
A present bitmap must be nonempty, fit the field count, mark only wire
kind 0 and have no overlap with the other bitmap. Unmarked kind 0 is
`int`, 1 is `str`, and 2 through 255 still encode class IDs 1 through 254. Readers that
use seven bits for the count reject records with bit 6 set.

Both byte kinds occupy one byte. Subsequent `int` fields and handles start
on eight-byte boundaries. The layout fingerprint uses 256 for `bool`
and 257 for `u8`, including when folded into a parent. This check detects
layout changes in unused fields subject to the existing 51-bit collision
limit. It provides no authentication. Class names that the type reader
resolves as builtins are rejected to keep owned fields unambiguous.

A class field can have the exact spelling `u8`. Scalar parameters and
results still use `bool` or `int`. Use `u8(n)` for narrowing and
`int(v.byte)` for unsigned widening. The portable verifier derives each
load and store kind from the checked field path, including the root's
write permission. Only exclusive or transferred roots permit writes.
It checks both ends of every block argument and bitwise operation.
Boolean returns, call arguments and branch conditions require a boolean.
Comparisons produce booleans. The IR interns literal 0 and 1 across both
types, so each use may select either. Other byte literals must be canonical
signed IR values, for example −1 for `u8(255)`.

The payload regression re-encodes a valid function with the original
signature and a fresh checksum. The ordinary SSA verifier and directory
reader must both accept each edited example before the portable reader
rejects the type mismatch.

## Linux static client

Run from the checkout root with `CF` set to the new compiler and `TMPDIR`
set to a writable disk directory. The client imports only the binary.

```bash
set -eu
d=$(mktemp -d "$TMPDIR/octets.XXXXXXXX")
mkdir "$d/src" "$d/client" "$d/bin"
cat > "$d/src/octets.cf" <<'CF'
class Box:
    live: bool
    code: u8
    inner: Item
    count: int
class Item:
    value: u8
    ready: bool
    name: str
    last: u8
c def change(mut box: Box, x: int) -> int:
    box.inner.value = u8(x)
    box.inner.ready = box.inner.value > u8(127)
    box.code = box.inner.value
    box.inner.last = u8(255)
    return int(box.code) + int(box.inner.last)
c def choose(take a: Box, take b: Box) -> Box:
    if a.inner.value > b.inner.value:
        return a
    return b
c def consume(take v: Box) -> int:
    if v.live and v.inner.ready:
        return int(v.code) + int(v.inner.value) + int(v.inner.last) + len(v.inner.name) + v.count
    return 0
CF
cat > "$d/client/app.cf" <<'CF'
from octets import Item, Box, change, choose, consume of c
def main() -> int:
    let a = Box(live=True, code=u8(0), inner=Item(value=u8(1), ready=False, name="Cof" + "fee", last=u8(2)), count=9)
    let b = Box(live=False, code=u8(1), inner=Item(value=u8(127), ready=False, name="t" + "ea", last=u8(0)), count=0)
    if change(a, 456) != 455:
        return 1
    if not a.inner.ready or not a.live or int(a.inner.last) != 255 or int(a.code) != 200 or int(a.inner.value) != 200:
        return 2
    let winner = choose(a, b)
    if consume(winner) != 670:
        return 3
    return 0
CF
for opt in -O0 -O1; do
    cc=("$CF" "$opt" -j 1 --verify)
    lib="$d/bin/octets.cflib"
    "${cc[@]}" "$d/src/octets.cf" --emit-lib -o "$lib"
    "${cc[@]}" -c "$lib" -o "$d/bin/octets.cfc"
    "${cc[@]}" "$d/client/app.cf" --static -I "$lib" -o "$d/bin/app"
    "$d/bin/app"
done
```
