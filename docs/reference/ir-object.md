# Coffee binary libraries (CFL2)

The compiler, linker and JIT use the same [function codec](../../coffee/ir/src/cflib.cf).
The build profile determines the default filename. With `--emit-lib`, the
compiler writes `app.cflib` for `app.cf`. Runtime builds use
`app.runtime.<target>.cflib`. The target includes ABI and ISA suffixes such
as `x86_64-linux-ms` and `riscv64-linux-rva23`. Aliases with identical
runtime tags, such as `x86_64-windows-gnu` and `x86_64-windows`, share a name.
Specify `-o app.cflib` to keep the old path.
An explicit output path can overwrite a different profile. Tools that supply
`-o`, including Tea, keep their chosen paths.

| Profile | Producer | Consumers |
|---|---|---|
| Portable | `coffee2 scale.cf --emit-lib` | `-I scale.cflib` on Linux, macOS and Windows, `-c`, `--emit-obj`, `--shared` on Linux (x86-64, AArch64, RV64), macOS (x86-64, ARM64) and Windows (x64, ARM64), JIT |
| Runtime v2 | `coffee2 app.cf --emit-lib=runtime -o app.cflib` | `cfjit app.cflib`, workers and embedding APIs for the matching OS, CPU, ABI and ISA profile |

For runtime debug information, add `-g` and keep `app.cflib.map` beside
the library. See [JIT entry points and isolation](../../coffee/jit/README.md)
and the [source-free client walkthrough](../architecture/cflib.md).
Rebuild unversioned and v1 runtime libraries from source and regenerate
native caches with the matching tools. Older readers reject version 2.
The portable format is unchanged.
The old `--emit-cir` option, `CIR1` modules and `CFL1` libraries are retired.
Renaming a file cannot upgrade it.

## Check a library before transfer

If the producer is unknown, run `coffee2 --inspect-lib plugin.cflib`.
The reader checks the checksum and decodes the entire runtime library for
its recorded target, even when it differs from the local machine. Portable
libraries have no target tag, so the reader uses the local target.

For deployment, use `--check-lib` on the build machine with the destination
target. Without `--target`, this checks against the compiler's default target.
With an explicit target both commands enforce the same checks.

```sh
coffee2 plugin.cf --emit-lib=runtime --target=x86_64-windows --features=fast --verify
coffee2 --check-lib plugin.runtime.x86_64-windows.cflib --target=x86_64-windows \
  --features=fast --entry=price --signature='(i64,i64)->i64'
```

Exit 0 means the standalone reader decoded the contents for that target.
Exit 1 covers read errors, invalid data and incompatibility. Invalid options
return 2. The operation reports the profile, target, decoded function and
global counts and literal storage. Runtime output also reports the encoded
OS, CPU, ABI, ISA extensions, build flags, features and the producer's
[optimization level](cli.md#code-generation-and-linking) as `opt=0` through
`opt=3`. Portable libraries do not store the level.

Use the [price example](../../coffee/jit/tests/win64/plugin.cf) for the
commands above. Omit `--signature` to print the lowered entry signature
without comparing it. For a runtime entry the checker also prints the
encoded record size in bytes and the count of local direct calls, including
repeated calls to the same function. A missing entry fails the check. The optional
comparison uses the exact scalar spelling printed by the reader, including
hidden parameters. An aggregate ID is local to its module and cannot be
used for a signature comparison. This check does not establish ownership,
borrowing or calling permissions. Verify those against the source API.

The runtime reader checks the target recorded in the file independently
of the filename. Even a pure function may depend on `when target.arch`.
To enforce application build features, pass the expected nonempty set to
`--check-lib`. Order and repetitions do not matter. Omitting this option
reports the stored features without enforcing a set. Portable files have no
build feature metadata. Use separate `-o` paths for different feature sets.
The check neither resolves external symbols nor executes the module.
Test calls in the destination host. Portable inputs requiring application
finalizers need an application link. Use the lowercase `.cflib` suffix with `-I`.

### Read a machine-readable inventory

Add `--json` to either inspection command. Check the exit status first.
Success writes one UTF-8 JSON object to standard output. A failed check
keeps the normal text diagnostic and exit status. The reader completes
the same checksum, target, full decode and requested entry checks before
writing any report.

```sh
coffee2 --inspect-lib plugin.cflib --json
coffee2 --check-lib plugin.cflib --target=x86_64-windows --entry=price --json
```

| Field | Meaning |
| --- | --- |
| `format`, `profile` | `"CFL2"` and either `"runtime"` or `"portable"` |
| `decode_target` | Target used for this check, including the target selected for a portable file |
| `version`, `target`, `os`, `cpu`, `abi` | Runtime layout version and the canonical target and ABI derived from the file |
| `extensions`, `build`, `opt` | Numeric ISA mask, build flags and optimization level from the [runtime header](#runtime-layout) |
| `features` | Array of build feature names in recorded order. An empty array means the producer recorded no features. |
| `external_symbols` | Array of explicitly referenced function names with no definition in the runtime module, once per name ID in first-reference order |
| `functions`, `globals`, `literal_bytes` | Counts from the fully decoded module |
| `entry`, `signature` | Present with `--entry`. Runtime entries also report `record_bytes` and `local_calls`. |

Portable files report `null` for `version`, `target`, `os`, `cpu`, `abi`,
`extensions`, `build`, `opt`, `features` and `external_symbols`. In particular,
`decode_target` does not identify the machine that produced a portable file.

The runtime symbol list covers the whole module even when you select an
entry. It follows live direct calls, function addresses and named drop or
clone operations. A symbol must have a nonempty UTF-8 spelling without
embedded NULs. The reader skips detached instructions and unused names.
It cannot predict indirect calls, helpers introduced by code generation
or which shared library will supply a symbol. An empty list therefore
does not establish that the host can run the module.

Run the [standalone regression test](../../coffee/driver/tests/test_library_json.py)
from the repository root with
`python3 -B coffee/driver/tests/test_library_json.py /path/to/coffee2`.

## Common header

Fixed integers are little-endian. Offsets and sizes count bytes.
Inside records, integers use signed 64-bit zigzag followed by unsigned
base-128 groups, low group first, with bit 7 indicating continuation.
Reject overlong encodings.

| Offset | Width | Meaning |
|---|---:|---|
| 0 | 4 | ASCII `CFL2` |
| 4 | 4 | FNV-1a 32 over bytes from offset 8 through EOF |
| 8 | 4 | Portable function count in bits 0 to 30, class table flag in bit 31. The runtime profile writes zero |

The checksum detects accidental damage. Use trusted inputs. The file
contains inspectable IR and offers no confidentiality or authentication.

## Portable directory

A nonzero count introduces an [index](../../coffee/ir/src/cflib_index.cf)
at byte 12. If bit 31 is set, read a class count (u8, 1 to 254) first. Each
class has a name, a count byte and ordered fields. Bits 0 to 5 give the field
count (1 to 32). Bits 7 and 6 select a `bool` bitmap and a `u8` bitmap,
respectively. An optional hex prefix `80 01 ss` precedes the count or
the 32-bit map escape. Here `ss` is a one-based `int` field number.
The reserved zero-count tag, version and selector must be complete and valid.
The [release contract](../../coffee/ir/tests/portable-drop-plan.md) binds
`cf_release_<Class>` in the application. An ordinary record pays no prefix.
An escape before the count selects required 32-bit maps.
In hex, `00` selects [i32](../../coffee/ir/tests/portable-record-i32.md),
`00 00` selects [u32](../../coffee/ir/tests/portable-record-u32.md)
and `00 40` selects both. Neither 00 nor 40 is a legal count byte.
Store the selected maps after the count in `bool`, `u8`, `i32`, `u32` order. Each occupies `ceil(count / 8)` little-endian bytes. Bit `j`
refines field `j` of wire kind 0. Reject empty, overlapping or out-of-range
masks and bits set on other kinds. [Verifier cases](../../coffee/ir/tests/portable-record-bytes.md)
cover byte loads, branch conditions and block arguments.
Each field
has a kind (u8) and a name. Kind 0 denotes `int`, 1 denotes `str`, and
2 to 255 denote the owned class with one-based ID `kind - 1` in table order.
Names use a u8 length followed by identifier bytes. A complete pass checks
forward references, rejects cycles and caps the expanded field count of
each root at 512, including every occurrence of a repeated child.

The function directory follows. Each function, including each private
helper, has one entry.

| Field | Encoding |
|---|---|
| Body length | u32, excluding the directory entry |
| Signature | u8 with arity 0 to 8 or escape 14 or 15 in bits 0 to 3 and a boolean result in bit 7 |
| Export length | u8, zero for a private function |
| Extended signature | Only for escapes 14 and 15. One u8 with arity 0 to 8 in bits 0 to 3, `&str` flag in bit 4, `&[int]` flag in bit 5, `&[int; N]` flag in bit 6 and a transfer flag in bit 7. Escape 15 requires at least one flag. |
| Parameter masks | One u8 per present mask. Start with signature flags 6, 5 and 4 for `bool`, `&int` and `&mut int`, then extended flags 4 through 7 for `&str`, `&[int]`, fixed arrays and `take str`. |
| Owner result | Only for extended bit 7. One u8, 0 for a scalar, 1 for a transferred string or 1 + class ID for a transferred instance. An owner result excludes a boolean result. |
| Class arguments | Only for escape 14. A nonempty u8 mask followed by one class ID per set bit in parameter order. Reinterpret the corresponding `&int`, `&mut int` and `take str` bits as read, write and take modes for that class. |
| Array lengths | One little-endian u32 for each fixed-array bit in parameter order. Counts range from 1 to 268435455. The reader checks the selected body's parameter lengths and constant element offsets. |
| Export | Identifier bytes without terminator |

Bit zero in each mask describes the first argument. Base parameter masks must
be nonempty, disjoint and confined to the declared arity. Other parameters
and results are `int`. The [producer](../../coffee/ir/src/cflib_emit.cf)
checks source types before lowering. The [reader](../../coffee/ir/src/portable_ir.cf)
checks the selected entry representations, loads, stores and direct calls.
Integer borrows permit direct reads and exclusive writes.
[Read-only views](../../coffee/ir/tests/portable_views.md) permit only
the length load. A string stores its byte count eight bytes before the
text pointer. An integer slice stores its element count eight bytes after
the descriptor address. Neither parameter grants element access.
[Fixed arrays](../../coffee/ir/tests/portable-arrays.md) allow aligned, in-range
constant element reads. A direct call can pass an original shared `&int` parameter to a
[private specialization](../../coffee/ir/tests/portable-generic-borrow.md).
That instance can use `&T` when `T` resolves to `int`. The existing
shared integer bit describes the slot. Other forwarding and returning a
borrow remain unsupported.

An [owned string](../../coffee/ir/tests/test_portable_owners.cf) carries
the entry parameter marker `ty = -2`. It permits a length read and a
direct return of that same owner. After body validation the target inserts null-checked
releases in reverse parameter order, omitting the returned owner. If
multiple paths drop the same argument they can share a cleanup block.
An edge supplies a null slot for the transferred owner. This does not
change the serialized function or the public ABI. Cleanup uses the target's `free`, a reserved export name. The
portable body cannot request arbitrary frees or forward the owner.

A [class parameter](../../coffee/ir/tests/test_portable_records.cf) has
`ty = -3 - (mode | (id << 2) | (layout << 10))`.
Flat records of integers and strings without a release binding use `layout = fieldCount | (stringBits << 6)`.
Records with `bool`, `u8`, `i32`, `u32`, nested classes or a release binding
set bit 51 and store a 51-bit fingerprint. Start with the field count.
For a bound release, fold 512 plus the selector, then each class name byte.
Fold each kind in order (use 256 for `bool`, 257 for `u8`, 258 for `i32` and 259 for `u32`), then the child's layout for a class field.
Each fold computes `((stamp ^ value) * 1099511628211) & ((1 << 51) - 1)`.
This compact check can collide. The reader also validates field paths and
permissions against the directory.
Modes 0, 1 and 2 mean read, write and take. The index reader computes offsets in
declaration order. Booleans and unsigned bytes use one byte with alignment one.
Both `i32` and `u32` fields use four bytes with alignment four. `int` and
pointers use eight bytes with alignment eight. Padding and partial field
accesses are invalid. The selected body must match its
directory even when it never accesses a field. Only `int`, `bool`, `u8`, `i32` and `u32` fields are
writable through an exclusive or transferred root. A pointer load may
traverse a child or read a string length. No interior pointer may escape. A returned
class must be a consumed entry parameter of that class. At every return
the consumer releases unreturned owners in reverse parameter order. For each
record it calls the optional binding, recursively visits owned fields in
declaration order and frees the allocation last. The ordinary scalar encoding
does not grow.

Bodies follow in ordinal order. Prefix sums of their lengths give direct
offsets. Calls use the callee ordinal. Private names, stored function
names and source lines are omitted. A named call starts at the chosen
export. Static linking starts at unresolved symbols. Both decode the
transitive callees. A complete object or persistent JIT load starts at
all exports. The checksum still reads the full file.

## Runtime layout

At offset 12 a byte stores the low bit of the optimization level in bit 0 and the
[target OS](../../coffee/ir/src/target_system.cf) in bits 1 to 3.
Bits 4 to 5 encode the required CPU. Values 1, 2 and 3 select x86-64,
AArch64 and RV64 respectively. Zero is invalid. Bit 6 is set for a
versioned runtime. Bit 7 must be zero.
Four u32 absolute offsets at 13, 17, 21 and 25 locate the representations,
string data, globals and functions respectively. The writer reserves
the offsets and fills them as each span starts.

| Span | Contents |
|---|---|
| Byte 29 | Runtime layout version, currently 2 |
| Byte 30 | ABI variant, 1 for Microsoft x64, 0 for the platform default on other CPUs and SysV x86-64 |
| Byte 31 | Required ISA profile, 0 for base, 3 for RV64 RVA22, 7 for RV64 RVA23 |
| Byte 32 | Bit 0 for debug, bit 1 for test and bit 2 for the high bit of the optimization level. Bits 3 to 7 must be zero |
| Bytes 33 to 36 | Feature list byte length N as u32 |
| Bytes 37 to 37+N, end excluded | Comma-separated feature names in build order. Each name uses ASCII letters, digits, dot, hyphen or underscore. N may be zero |
| Names, from byte 37+N | Count, then length and bytes per interned name |
| Representations | Count, then component count and representation IDs per aggregate |
| Strings | The raw string pool, bounded by the next offset |
| Globals | Count, then name ID and size for each global |
| Functions | Six totals for functions, instructions, blocks, edges, pool entries and name bytes, followed by function records |
| Function index | Count followed by one descriptor per function in record order |
| Last four bytes | Absolute u32 offset of the function index |

Decode the level as `(byte[12] & 1) | ((byte[32] >> 1) & 2)`.
The reported build flags use only the low two bits of byte 32.

Each descriptor starts with the absolute u32 offset of a function record.
Zigzag integers follow in order, giving its name ID plus one, result
representation, parameter count and each entry parameter representation.
A final zigzag integer packs the local call count in bits 2 and above.
Bit 0 signals a remaining direct Coffee call and bit 1 identifies scalar
instructions with no external calls. One zigzag callee ordinal follows
per local direct call, in instruction row order. Ordinals start at zero.
Calls detached by inlining have no successor and contribute no dependency.
The next offset bounds the record. The last record ends at the index.

The [full reader](../../coffee/ir/src/cflib_runtime.cf) measures record
spans and checks names, signatures, call flags and dependency lists against
every decoded function. `--check-lib` performs this check even for a single
requested entry. `read_cflib_indexed` retains the descriptors and the
name-to-function mapping without borrowing input memory.

The [selective reader](../../coffee/ir/src/cflib_unit.cf) accepts a private,
immutable snapshot. `rd_runtime_plan` checks the whole-file checksum, target,
metadata, all descriptor and record boundaries, name bytes and column totals.
Only acyclic modules with supported scalar signatures and local calls may
defer column decoding. Other modules use the full reader. Each requested
unit must include all its callees. `rd_runtime_unit` decodes those records,
checks their signatures and dependencies against the directory, validates
call arguments and runs the IR verifier before code generation. An invalid
cold body may therefore fail on first use. Use `--check-lib` for a complete
decode before deployment. If scheduling fails, `rd_runtime_finish` decodes
all bodies from the same snapshot without reinstalling global data.

The producer retains user entries and follows references to implicit
runtime helpers. It omits unused helper bodies. The full reader bounds totals
against remaining bytes, [allocates columns](../../coffee/ir/src/lib.cf)
once, checks each function fits and verifies final counts. Names, OS
calls and runtime data can bind a module to the selected system. The
native backend still chooses registers, calling convention and final layout.

## Shared function records

Each record starts with function ID plus one, result representation,
instruction count, block count, edge count, pool length and name length.
Each column uses the associated local row count.

| Order | Encoding |
|---|---|
| Name bytes | Dense integers |
| `op rep ty a b c aux nx pv uses ln fwd blk` | Dense `op rep a uses`, row-relative `nx pv`, sparse `ty b c fwd` with default −1, sparse `aux` with default 0, deltas for `ln blk` |
| `bfirst blast pfirst plast npar` | Dense block columns |
| `efrom eto eargs eargn` | Dense edge columns |
| Pool | Dense integers |

Sparse and delta columns use one mask byte per group of up to eight
rows. Bit 0 describes the first row. Only set bits consume integers.
Delta columns start at zero, carry the last value across groups and add
each encoded difference. Unused high bits in the last mask must be zero.

[Column tests](../../coffee/ir/tests/test_cflib_layout.cf) cover group
boundaries, signed extremes, truncation, offsets and row totals.
[Round trips](../../coffee/ir/tests/test_cflib.cf) compare native output.
[Runtime tests](../../coffee/ir/tests/test_cflib_runtime.cf) exercise version
errors, feature syntax, corrupt indexes, signatures and target profiles.
[Portable tests](../../coffee/ir/tests/test_portable_ir.cf) check selective
decoding. Separate suites cover [boolean signatures](../../coffee/ir/tests/test_portable_bool.cf)
and [borrow contracts](../../coffee/ir/tests/test_portable_borrow.cf).
