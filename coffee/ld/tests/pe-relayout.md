# Reusing native COFF addresses during patching

Run from coffee/ld with the seed tools on PATH and temporary storage on disk.

```bash
tea test --compiler "$(command -v coffee2)" -j 1 tests/test_pe_relayout.cf
```

The native linker indexes and checks definitions, then traces references
and rejects ARM64 branches to data. Once layout has filled in the unit's
final external addresses, the linker sets `bound`. The patch loop can then
read those addresses directly. Symbol zero still needs its private constant pool
and offset check. Portable links retain their original local symbol lookup.

The test reuses a caller while the provider grows both its constant pool
and its writable prefix by 4 KiB, then restores the original provider.
It checks full-image fingerprints from e62a873 for both layouts on AMD64
and ARM64, and compares the restored output byte for byte. Negative cases
cover a bad private offset, a bad data definition and an ARM64 branch to
another object's data. The linker reuses this information only for
the duration of a single link.

For a larger comparison, follow [the merge benchmark](pe-merge.md) with
e62a873 as baseline. Each of 6,144 live functions references four functions,
a global and an import. The global uses one AMD64 relocation or two ARM64
relocations. None target symbol zero. This eliminates 36,864 AMD64 or
43,008 ARM64 COFF section-number reads per link in the patch loop, by
construction. The relocation stream and instruction addends are still read.
