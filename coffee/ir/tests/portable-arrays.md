# Portable fixed-array checks

A portable export can borrow a contiguous array of signed 64-bit integers.
The caller passes only the address of the first element. The declaration
specifies the length, saving an extra word at the call site.

```coffee
c def blend(x: &[int; 3], y: &[int; 5]) -> int:
    return x[0] + x[len(x) - 1] + y[1] + len(y)
```

The CFL2 signature extension uses bit 6 for a fifth borrow mask. After all
masks, each set array bit contributes one little-endian u32 element count
in parameter order. Counts range from 1 to 268435455 so the complete layout
fits a signed 32-bit byte displacement. Source lengths use decimal digits
with optional separators. Signatures without arrays keep their byte encoding.

The index reconstructs the exact `.cfc` declaration. When loading a selected
function, the reader checks each count against the corresponding entry
`Param.ty` and restores the normal reference marker for code generation.
To read an element, use a constant, eight-byte-aligned `Field` offset from
that parameter followed by an i64 `Load`. The producer converts only proven in-range
constant indices. Runtime indices, stores through the array, pointer results
and passing a borrowed pointer to another portable function are unsupported.

## Focused tests

- [IR checks](test_portable_arrays.cf) exercise both optimization levels,
  mixed signatures, the largest extent and invalid source types. The test
  reseals altered records to check masks, counts, offsets, loads, stores
  and pointer use independently of checksum rejection.
- [Linux call test](../../driver/tests/test_portable_array_call.cf) compiles a
  client from the generated declarations, links the selected export with
  Coffee's static linker and checks a result above 32 bits. It also checks
  that the front end rejects a different length and a different element type.

From the repository root with the seed compiler on PATH, run the two tests
in a disk-backed work directory.

```bash
set -eu
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
inc=(-I coffee/ir/src -I coffee/ld/src -I coffee/own/src -I coffee/types/src
     -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src)
coffee2 coffee/ir/tests/test_portable_arrays.cf "${inc[@]}" \
    -j 1 -O0 --verify --no-cc -o work/test_portable_arrays
coffee2 coffee/driver/tests/test_portable_array_call.cf -I coffee/driver/src "${inc[@]}" \
    -j 1 -O0 --verify --no-cc -o work/test_portable_array_call
(cd work && ./test_portable_arrays && ./test_portable_array_call)
```
