# Signed 32-bit fields in portable CFL2 classes

In a portable class, an `i32` field occupies four bytes starting at the
next four-byte boundary. `bool` and `u8` still use one byte, while `int`,
`str` and owned children use eight-byte alignment and storage. Children
remain handles. Public scalar signatures are unchanged.

## Record directory

For records containing `i32` without `u32`, prefix the field count with
one zero byte. [Records with `u32`](portable-record-u32.md) use a two-byte prefix. The next byte is the [existing count and flags](portable-record-bytes.md).
Write the optional `bool` and `u8` maps in that order, then the required
`i32` map. Each present map is a nonzero little-endian bitmap of exactly
`ceil(n / 8)` bytes. All bits must be in range, pairwise disjoint across
maps and attached to wire kind zero. Unmarked zero still means `int`.
Tags 1 through 255 retain their previous meanings. Older readers reject the
escape. Records without 32-bit fields keep their existing encoding.

The internal kind 258 contributes to the layout fingerprint, recursively
including unused children. The existing 51-bit fingerprint can collide.
It does not authenticate the input. Limits remain 32 fields per class,
254 classes and 512 expanded fields per layout.

## Validation

[The regression](test_portable_record_i32.cf) checks recovery of declarations,
owner cleanup, the highest field and class IDs, invalid bitmaps, layout
mismatches and re-encoded functions with valid checksums and ordinary SSA.
Only exact field starts are addressable. Loads and stores must use
`Rp.I32` values. A store requires an exclusive or transferred root.
Signed values widen to `int` with `SExt`, including after arithmetic
and control-flow joins. Unsigned comparisons, logical right shift,
unsigned division and zero extension conflict with a signed field value.
Use `i32(n)` to narrow an `int`. Coffee can widen a `u8` into an `i32`
before storing it. A raw byte store to that field is invalid.

## Binary-only client

Run from the checkout root with the rebuilt compiler in `CF` and a
writable disk directory in `TMPDIR`. The [provider](portable/signed_fields.cf)
and [client](portable/client/signed_client.cf) exercise both signed limits,
truncation, arithmetic overflow, nested writes, unchanged neighboring
fields and consumption of a class owning a string. The same library
includes a [private generic helper](portable-generic-borrow.md)
with a shared integer parameter. The client passes a negative signed field
through a local integer to select the other field. Success returns 42.

```bash
set -eu
src=coffee/ir/tests/portable
out=$(mktemp -d "$TMPDIR/signed-fields.XXXXXXXX")
for opt in -O0 -O1; do
    cc=("$CF" "$opt" -j 1 --verify)
    lib="$out/signed_fields.cflib"
    "${cc[@]}" "$src/signed_fields.cf" --emit-lib -o "$lib"
    "${cc[@]}" -c "$lib" -o "$out/signed_fields.cfc"
    "${cc[@]}" "$src/client/signed_client.cf" --static -I "$lib" -o "$out/client"
    rc=0
    "$out/client" || rc=$?
    test "$rc" = 42
done
```
