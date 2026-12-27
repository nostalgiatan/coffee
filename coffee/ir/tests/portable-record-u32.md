# Unsigned 32-bit fields in portable CFL2 classes

For a field declared as `u32`, use `u32(n)` to narrow an integer and
`int(record.field)` to widen the stored value. Widening preserves the full
range from 0 through 4294967295.

The [provider](portable/unsigned_fields.cf) and
[client](portable/client/unsigned_client.cf) exercise a nested class,
wraparound, signed and unsigned neighbors, a branch, a loop, shifts,
division, remainder and ownership transfer. Public scalar arguments and
results remain `int` or `bool`.

## Directory

The [directory reference](../../../docs/reference/ir-object.md#portable-directory)
lists the prefix bytes. A record with `u32` uses `00 00` when it has no
`i32` fields or `00 40` when it has both. An i32-only reader interprets
the second byte as a count with zero fields and rejects the record.
Records without `u32` keep their existing bytes.

The next byte carries the actual count and byte-field flags. Emit each
present bitmap once in `bool`, `u8`, `i32`, `u32` order. The maps are
nonempty, disjoint, little-endian and exactly `ceil(count / 8)` bytes each.
Only a field with wire kind zero can be marked. The decoder rejects
bits past the count and truncated maps. For example, fields in order
`bool, u32, u8, i32, u32` have header and maps `00 40 c5 01 04 08 12`.

The internal kind 259 enters the recursive layout fingerprint even for
an unused field. The fingerprint has 51 payload bits and can collide.
Both 32-bit kinds use four-byte alignment and storage. Only exact field
starts are addressable. Writes require an exclusive or transferred root.
The limits remain 32 fields, 254 classes and 512 expanded fields per root.

## Body checks

`Rp.I32` carries either signedness. The verifier connects types through
arithmetic, equality, stores and block arguments. Ordering, division,
remainder, high multiplication, right shift and widening constrain
the signedness. Widening requires `SExt` for a signed field and
`ZExt` for an unsigned field. Canonical 32-bit IR literals may serve either
type, including −1 for `u32(4294967295)`. Narrowing from `int` creates a
new 32-bit value. A direct same-width cast leaves no instruction in
the IR, so it cannot justify changing a field's signedness.

[The regression](test_portable_record_u32.cf) checks malformed directories,
capacity limits and a child layout swap. It reseals edited function bodies
and checks ordinary SSA and the index before expecting portable rejection.

## Linux static client

Run from the checkout root with the rebuilt compiler in `CF` and a writable
disk directory in `TMPDIR`. The client imports the binary alone.

```bash
set -eu
src=coffee/ir/tests/portable
out=$(mktemp -d "$TMPDIR/unsigned-fields.XXXXXXXX")
for opt in -O0 -O1 -O2 -O3; do
    cc=("$CF" "$opt" -j 1 --verify)
    lib="$out/unsigned_fields.cflib"
    "${cc[@]}" "$src/unsigned_fields.cf" --emit-lib -o "$lib"
    "${cc[@]}" -c "$lib" -o "$out/decls.cfc"
    "${cc[@]}" "$src/client/unsigned_client.cf" --static -I "$lib" -o "$out/client"
    rc=0
    "$out/client" || rc=$?
    test "$rc" = 42
done
```
