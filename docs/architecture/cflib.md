# Coffee binary libraries

[简体中文](cflib.zh-CN.md) · [Architecture](README.md) · [Validation](validation.md#cfl2)

The [CFL2 format](../reference/ir-object.md) has two profiles that share
the same function records. The [producer](../../coffee/ir/src/cflib_emit.cf)
checks semantics, types and ownership before lowering the source. For a
portable library, the consumer chooses the machine and calling convention.
The resulting executable runs without the compiler or JIT.

Use `--emit-lib=runtime` for applications, OS services and JIT modules
with strings, global data or aggregates. Runtime v2 stores the target OS,
CPU, ABI, ISA profile, build features, section offsets, column counts,
function signatures and local call dependencies. A managed host can
decode a scalar entry and its callees together after checking the whole
snapshot and its directory. Only reachable implicit helpers are
included. For the same [two functions](examples/cflib/scale.cf), the
runtime library takes 758 bytes at `-O0` on x86-64 Linux and the portable one takes 155.
The default names are `scale.cflib` and `scale.runtime.<target>.cflib`.
Runtime names retain ABI and ISA suffixes such as `-ms` and `-rva23`.
Use `-o` to preserve a specific path or separate feature variants.
Run `coffee2 --inspect-lib FILE` to read the recorded runtime target, then
[check the destination target](../reference/ir-object.md#check-a-library-before-transfer) with `--check-lib`.

For a Linux guest, [Tea](../reference/tea.md#tea-jit) reads the JIT
executable before emitting a runtime library. Check the guest with
`qemu-aarch64 ./cfjit.aarch64 --print-target`. Rebuild unversioned and v1 runtime modules from source, even for the same
target. Also rebuild any runtime module whose target differs from the host.

## Ownership at the portable boundary

A portable export can forward a moved string or an approved owner class
through a private generic identity helper of the form `(take T) -> T`.
It can wrap a checked selector that returns one of two owned arguments.
The compiler verifies the template and the actual arguments before
[erasing the helper](../../coffee/ir/tests/test_portable_owner_forward.cf).
The public signature and release binding still describe the concrete type.
Changing the body, borrowing the argument or nesting arbitrary selectors
falls outside that rule. Consumers need no new ABI tag.

[Selective reads](../../coffee/ir/tests/test_portable_selective.cf) reserve
the name index once from the directory. They still register every ordinal,
including private names. Only the requested closure's bodies are decoded.
The directory work remains linear in the number and total length of names.
See the [timings](performance-paths.md#interface-edits) for sparse and full
reads. The compiler's [local import view](modular-bootstrap.md#checked-imports)
has a different purpose and stays outside the published library.

## Build once and choose a consumer

Use the full Linux x86-64 tools on `PATH` from the repository root. All
commands below use the same library. The [client](examples/cflib/client.cf)
imports `from scale import scale of c` and adds two to the result.

```bash
src=docs/architecture/examples/cflib
out=target/scale
mkdir -p "$out/shared"
coffee2 "$src/scale.cf" -O0 --emit-lib -o "$out/scale.cflib"
cp "$src/client.cf" "$out/client.cf"
coffee2 "$out/client.cf" -I "$out/scale.cflib" --incremental "$out/obj" --time -o "$out/app"
"$out/app" || test "$?" = 42
coffee2 "$out/scale.cflib" --target=aarch64-macos --emit-obj -o "$out/scale.o"
coffee2 "$out/scale.cflib" --shared -o "$out/shared/libscale.so"
coffee2 -c "$out/scale.cflib" -o "$out/shared/scale.cfc"
coffee2 "$out/client.cf" --no-cc -I "$PWD/$out/shared" -o "$out/dynamic"
"$out/dynamic" || test "$?" = 42
cfjit --worker --timeout-ms=5000 "$out/scale.cflib" scale i64 "$out/result-$$" 11
cat "$out/result-$$"
```

The last command prints `i64 40`. The [automated check](../../coffee/driver/tools/check-cflib.sh)
adds Tea, invalid inputs, changed roots and a corrupted cache record. For
example, with tools built into `target/bin`, run
`coffee/driver/tools/check-cflib.sh "$PWD/target/bin" target/check`.

## Two decisions per consumer

**Linking decides how code arrives. Dispatch decides whether a caller can
choose an implementation at runtime.** A built-in codec and a loaded codec
can implement one table. A plain call to a shared math library need not
acquire a plugin handle.

| Binding | Selected by | Ordinary calls | Replaceable instance |
|---|---|---|---|
| Static | Build graph, linker consumes `.o` or `.a` | Direct symbol | Optional built-in table |
| Shared | Build graph, system loader resolves a recorded dependency | Imported symbol | Optional table pinned for process lifetime |
| Load on demand | Host opens an approved library at runtime | No permanent import | Versioned query, table and module lifetime |
| Host | Embedding application supplies callbacks | As declared by the host | Instance owned by the host |
| JIT | Host explicitly selects a compatible library | Named JIT entry | Adapter holding a live context and module |

The first two are per-dependency link choices. The last three need a
runtime API. A program may statically link its parser and dynamically
link its database driver. A fully static *executable* profile must reject
required shared dependencies. A statically linked library can still have
dependencies of its own. A sandbox policy is a separate decision.

On Linux, macOS and Windows, `tea build --lib` produces `target/build/<package>.cflib`.
A consumer can use this dependency. The module name comes from the file stem.

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
```

Tea defaults to static binding. Linux hosts on x86-64, AArch64 and RV64 also support
[`link = "shared"`](../reference/tea.md#portable-libraries). The lock pins
the manifest and the binary's SHA-256. Deploy the generated shared files
next to the client. The compiler can also emit a shared library directly.
The full driver can also turn one source or portable library into a
[Windows DLL](../../coffee/ld/tests/pe-shared.md) with `--target=x86_64-windows --shared`
or `--target=aarch64-windows --shared`. This path exports named functions.
On macOS, `--shared` emits a [Mach-O dynamic library](../../coffee/ld/README.md#mach-o-links)
for x86-64 or ARM64 with a restricted set of libSystem imports.
Tea's shared dependency deployment still targets Linux.

The ELF linker handles one Linux PIC object for x86-64, AArch64 or RV64,
binds internal calls locally and exports `c def` functions. It can resolve
[memory operations, `strcmp`, `strlen`, `write` and `exit`](../../coffee/ld/src/shared_elf.cf)
through libc. A failed bounds check in a trusted library can terminate the host. Other external imports and unsupported relocations fail. A deployed shared
dependency still needs the operating system loader.

The full compiler also accepts `-I host.cflib --no-cc` for PE and Mach-O
on x86-64 and ARM64. Both paths recheck each library digest and decode the
functions referenced by the client. [This client](../../coffee/driver/tests/portable/binary.cf)
combines a writable global with a call into the same portable library on
all four targets. PE can import cleanup from the CRT. The built-in Mac linker resolves
[53 libSystem calls](../../coffee/ld/tests/mach-imports.md) including `free`.
With `--emit-obj`, both targets read the binary declarations and leave
client references unresolved for the final link.

## Smallest useful contract

The portable profile accepts zero to eight `int`, `bool`, `&int`,
`&mut int`, `&str`, `&[int]`, `&[int; N]`, `take str` or acyclic class parameters. Results are `int`, `bool` or one transferred owner. At least one
function must be a `c def` export. Branches, loops, recursion and direct
scalar calls are allowed. A private generic helper can also read an
[explicit shared `&int`](../../coffee/ir/tests/portable-generic-borrow.md)
passed by name. A private `&T` parameter also works when specialization
resolves `T` to `int`. The specialized instance keeps its integer borrow mask.
For [private boolean reads](../../coffee/ir/tests/test_portable_bool_borrow.cf),
pass `&flag` for a named local or parameter to `&bool` or `&T` specialized to `bool`.
When every use is a direct dereference, the producer checks the original borrows,
passes the scalar by value and checks the rewritten program. This adds no wire
format or public boolean reference. Mutable generic borrows remain unsupported. Target conditions, external imports, globals,
arbitrary memory operations and general runtime services are excluded.
String and integer slice borrows support only `len`. The producer and
consumer check the [length field layout](../../coffee/ir/tests/portable_views.md).
[Fixed arrays](../../coffee/ir/tests/portable-arrays.md) support reads at
constant, in-range positions. Length travels with the signature.
[Private generic functions](../../coffee/ir/tests/portable_generic.md)
specialize to `int` or `bool` on the producer. Consumers see only the concrete exports.

An [owner selector](../../coffee/ir/tests/test_portable_owner_selector.cf)
can also choose between two distinct named `take` arguments of the same
string or class type. The private helper must return one input on each
branch of a boolean test. After checking the program, the producer rewrites
a direct tail call in the export to those two returns. The resulting bytes
match an explicitly branched export. No generic body or type parameter
crosses the boundary.

[Selections can nest](../../coffee/ir/tests/test_portable_owner_tree.cf) when
every leaf is a distinct named `take` argument of the same type and
every test is a supported boolean input. The producer validates the whole
tree before rewriting it. The eight argument slots bound the tree. If the
class or any descendant has a release binding, only the one-level form
is allowed. Deferring an intermediate drop could change the order of
observable releases. The wire format is unchanged.

```coffee
c def update(x: &mut int, y: &int) -> int:
    *x = *x + *y
    return *x
```

The [string example](../../coffee/driver/tests/portable/formatter.cf)
exports `longer(take x: str, take y: str) -> str`. Each exit returns one
original input and frees the other. A scalar result releases all transferred
strings. The consumer cannot use a moved argument again (E302) or substitute
a borrowed pointer (E100). The current profile disallows storing, forwarding
or constructing new owners. The caller and library must share the allocator
and Coffee string layout.

A consumer can call `update(&mut x, &y)`. The generated declaration
preserves both modes. Passing `&x` as the second argument conflicts with
the first and produces E401. A borrow may only access its integer during
the call. Only the private shared case above permits forwarding. Storing or
returning the pointer is unsupported. The same restrictions apply to borrowed classes. The [directory](../reference/ir-object.md#portable-directory)
uses optional masks so existing all-integer signatures cost six bytes
plus the export name.

### Transfer a class without shipping its source

The [provider](../../coffee/driver/tests/portable/boxes.cf) publishes a flat
`Box` with two integers and one owned string. The [consumer](../../coffee/driver/tests/portable/box_client.cf)
imports the class and functions together. No type declaration is repeated.

```coffee
from boxes import Box, change, choose, finish of c

def main() -> int:
    a = Box(x=10, title="hello", n=7)
    b = Box(x=7, title="tea", n=6)
    change(a, 20)
    winner = choose(a, b)
    return finish(winner)
```

`change` borrows the instance exclusively. `choose` takes both inputs,
returns the larger one and drops the other on that path. `finish` reads
the result, drops its title and the object, and returns 42. The caller
cannot reuse either input or pass an unrelated class with identical fields.
Both sides must use the same Coffee allocator and layout.

The [binary directory](../reference/ir-object.md#portable-directory) carries
up to 254 named classes with 1–32 ordered fields each. Fields may be
`int`, `bool`, `u8`, `i32`, `u32`, `str` or another owned class.
[Signed](../../coffee/ir/tests/portable-record-i32.md) and
[unsigned](../../coffee/ir/tests/portable-record-u32.md) 32-bit fields occupy
four bytes at four-byte boundaries. The verifier tracks signedness across
arithmetic and block arguments, including at loop joins. It checks extension,
comparison, division and shifts before selecting native instructions. Forward references are allowed.
[Boolean fields](../../coffee/driver/tests/portable/switches.cf) and [unsigned bytes](../../coffee/driver/tests/portable/octets.cf) have distinct types and one-byte alignment. Use `u8(n)` to narrow and `int(v.code)` to widen a byte. Scalar signatures still use `int` or `bool`.
The reader computes aligned offsets once and reuses them for field access
and recursive cleanup. Padding is inaccessible.
Every root must expand to at most 512 fields, counting repeated children.
Cycles are rejected before code generation. A
read-only parameter may use `T` or `&T`. Use `mut p: T` or `p: &mut T` to
update integers (including `i32` and `u32`), booleans or bytes and `take p: T` to transfer ownership. The portable body
can read string lengths. In [the parcel library](../../coffee/driver/tests/portable/parcels.cf),
`raise_cost` writes `p.item.cost` through the exclusive root. `select_parcel`
returns one whole owner and destroys the other from the inside out. The
[client](../../coffee/driver/tests/portable/parcel_client.cf) builds both trees.
Returning a child, replacing a pointer, packed classes, methods,
inheritance, arbitrary destructor bodies and owner construction in the library are outside
this profile. Class and export names must be distinct across linked libraries.

The [index](../../coffee/ir/src/cflib_index.cf) checks lengths, names,
duplicates and checksum. The reader still reads and checks the whole file.
Only selected bodies are decoded. A Linux static link starts at unresolved
symbols. A named JIT call starts at one export. Object output, shared output
and persistent JIT loads start at all exports. All follow transitive calls.
Validation includes the selected signatures, operand bounds, control flow
and the normal SSA verifier. Use trusted inputs. Checksums catch accidental
damage. Anyone able to use the compiler can inspect the IR.

## Provider lifetime and failure

Linux pthread hosts can use `cfjit_owner_new` for a context that exposes
only checked calls. `cfjit_owner_replace` publishes a new generation
while eligible calls finish on the old one. The last returning call
releases its mapping. `cfjit_owner_drain` polls without waiting, including
inside a callback. See the [concurrency contract](../../coffee/jit/include/cfjit.h)
and [threaded test](../../coffee/jit/tests/embed_owner.c).

An [interface requirement](../../SYNTAX.md#interface-constraints) with
shared `self` can match a typed function field. Generic specialization
checks the signature. Each call reads the current field, so changing the
callback changes behavior without compiling another specialization.

On Linux, [`JitModule.replace`](../../coffee/jit/src/jit_module.cf) uses
`cfjit_swap`. The registry must have no active calls, concurrent edits or
unreaped jobs for that context. A busy context returns −6. A successful
swap rebinds importers and unmaps the previous module before returning.
Failure keeps the previous module callable. Hosts retaining raw addresses
must stop using them first or use `cfjit_replace` and unload later.
See the [threaded regression](../../coffee/jit/tests/embed_swap.c).

The Linux [managed owner](../../coffee/jit/README.md) also offers
`cfjit_owner_replace`. An overlapping exclusive call keeps its original
transitive imports until return, even through repeated replacements.
Surviving import slots then switch to the latest published providers
before retired images are unmapped. Raw addresses have no such guarantee.

A [managed checked call](../../coffee/jit/tests/leases/host.cf) can also
overlap other readers through an acyclic chain of stateless integer or void
exports and explicitly parallel host callbacks. The owner verifies every
import of each linked image and pins each distinct provider once. Publication can advance the logical binding
while existing readers use the old slots. A call that needs stale slots
returns `-6` until the last such reader installs the newest addresses.
A stateful provider requires exclusive execution.

### Portable resource cleanup

[An example library](../../coffee/ir/tests/portable/release_fields.cf) selects
one integer field with `def __drop__(self): cf_release_Guard(self.value)`.
The [application](../../coffee/ir/tests/portable/client/release_client.cf)
defines the C ABI function. A consuming return and the caller's own
cleanup use the same binding. A forwarded result remains live. A missing
or incompatible definition produces E115. The [contract](../../coffee/ir/tests/portable-drop-plan.md)
covers static links. Standalone objects from that library, shared images
and JIT loads lack a checked application binding and are rejected.

A checked [async client](../reference/async.md#keeping-an-imported-owner-alive)
can move a resource into a task. The directory computes ownership through
nested fields without adding a wire flag. The driver passes the module,
class and function result identities to each fresh parse. The ordinary
type and ownership checks still run. [Local aliases](../../coffee/ir/tests/portable/client/frame_alias_client.cf)
for a class or factory preserve the checked export identity. This also lets completion describe a
parent as a resource even if only its child has a release hook. A checked
plain class can also survive a wait. Removing an optional hook changes the
cleanup contract and invalidates the affected units. The new directory
still supplies the class layout and ownership evidence.

When multiple returns drop the same parameter, the reader can emit one
cleanup tail. Each edge passes the result and the potentially live owners.
A null slot suppresses the drop of the transferred parameter. Unconditional
owners keep their original slots. The join preserves reverse parameter
order and the release order within each object.

### Designing an external provider

For a small fixed API the direct entry maps to a C function. An optional
versioned query returns a read-only table with ABI major, byte length and
typed callbacks. [The example](examples/cflib/api.h) models one stateless
function. The consumer specifies the minimum prefix it understands. Only
append fields within one major. A signature, calling convention, ownership
or layout change needs a new major. A compatible table length alone cannot
establish that a library is trustworthy.

For stateful services, carry opaque instance state and its owning module
together. Reserve a producer-supplied release callback. A borrowed slice
lasts through the call only. The allocating side releases returned storage.
Encode recoverable errors as status plus explicit output at the ABI boundary.
Do not unwind across the host. Document thread affinity and reentrancy.
Keep raw function addresses inside the adapter.

On a replacement, open and validate the candidate, create its instance,
then switch new callers to it. A failed candidate leaves the old instance
active. Keep old calls, callbacks, dependents and owned results pinned to
their original implementation. Drain them and run their release callbacks
before closing the module. Start with process-lifetime pinning where that
cannot be proved. Concurrent replacement is outside the example's scope.
A worker needs messages and handles instead of process-local pointers.

## Resolution precedes linking

The [LSP](../../coffee/lsp/README.md) reads declarations without running
code and rechecks the file digest on the next analysis. The compiler checks
that the library bytes are unchanged between typing and linking.
[Incremental linking](../../coffee/driver/src/portable_link.cf) stores a
sealed native object per build context, content digest and selected export
set. The context includes the compiler, working directory and complete
command line. A damaged record is a miss. Changing the selected function
can select another record even with identical library bytes.

The [Coffee JIT owner](../../coffee/jit/src/jit_module.cf) requires an
exclusive borrow for synchronous calls and replacement. Its destructor
closes the context. An [async host](../../coffee/jit/tests/isolated/task_module.cf)
lets one task release the context on cancellation while another resumes,
replaces its implementation and closes on return. This proof covers a
single cooperative thread. The existing host ABI still synchronizes calls
that can overlap. Keep raw handles and callbacks outside this ownership proof.

For core libraries, start with `core` for data and allocation contracts,
`platform` for selected host calls, and `std` for APIs composed from both.
An embedded consumer could provide its own platform functions. A JIT host
could bind those same declarations through an explicit registration table.
Keep each part independently selectable. The [compiler profiles](../reference/profiles.md)
are a useful test case for that boundary.

| Change | Minimum work under the proposal |
|---|---|
| Static code only, stable interface | Verify affected objects and relink dependents |
| Shared body only, stable imports, loader identity and ABI | Verify and redeploy, restart startup-bound clients |
| Provider replacement | Validate a fresh instance and retain previous generations while in use |
| Public signature, exposed layout or ownership | Recheck clients, regenerate affected calls and relink |
| Host or target selection | Re-resolve dependencies and discard incompatible cached plans |

These rules assume an opaque boundary. Cross-module inlining, embedded
constants and generic bodies need their own dependency fingerprints.

## Run the binding experiment

From the root on Linux x86-64 with current `coffee2` and `cfjit` on
`PATH`, plus `cc`, `ar` and `readelf`, run the following.

```bash
docs/architecture/examples/cflib/check.sh
```

The [probe](examples/cflib/check.sh) compiles one Coffee PIC object.
The same [Coffee client](examples/cflib/client.cf) uses an explicit object,
an archive and a startup dependency. All three return 42. Coffee's
`--no-cc` links the dynamic client. This independent ABI experiment uses the system compiler for the shared library and C table adapter. A [C host](examples/cflib/host.c)
uses the linked and loaded providers together, rejects a mismatched ABI
and an oversized table request, closes the loaded handle and calls the
built-in implementation again. A separate runtime library worker returns 40 for
`scale(11)`. The native clients add 2. This probe predates the portable encoding.

## Removing build dependencies

1. Extend the checked integer release contract to additional resource types
   before exporting generic bodies. Reuse the language's `interface` checks.
2. Generate versioned dispatch tables and extend Tea's shared selection.
   Distinguish deployment identity from the build lock.
3. Share layout decisions with ELF, PE and Mach-O, then validate incremental
   replay against a fresh link per format. Reject stale imports or addresses.
   For portable workers, define resource and host-access policies separately
   from fault recovery. Keep untrusted native code outside this experiment.

## What the prototype changed

An earlier, separate native-archive experiment packed the declaration and four Linux ELF variants.
The x86-64 SysV and Microsoft conventions, AArch64 and RV64 clients all
returned 42. The latter two ran under QEMU. A separate JIT call returned
40. Fifteen negative cases covered invalid members, declarations, digests,
target selection and legacy IR. The sample grew from 5,600 to 80,107 bytes with
a full runtime. The earlier portable encoding used 209 bytes at `-O0`.

In a control run a SysV caller linked the Microsoft-convention object
because both had the same ELF machine number. It returned **1** instead of
**42**. The producer must bind the convention to the object at build time.
A cache fingerprint alone cannot authenticate it. Repeating the experiment
with COFF and Mach-O needs matching static-input adapters. Cross-host
distribution, concurrent extraction and ABI evolution remain open.
