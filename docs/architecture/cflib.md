# Portable Coffee libraries

[简体中文](cflib.zh-CN.md) · [Architecture](README.md) · [Validation](validation.md#portable-ir)

One `.cflib` carries a public signature index and a closed set of Coffee IR
functions. The consumer chooses the machine and calling convention. The
[producer](../../coffee/ir/src/cirgen.cf) runs semantic, type and ownership
checks once. The [reader](../../coffee/ir/src/portable_ir.cf) restores the
same function representation used by CIR and passes it to the existing
backends. A linked executable runs without the compiler or JIT.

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
| JIT | Host explicitly selects compatible CIR | Named JIT entry | Adapter holding a live context and module |

The first two are per-dependency link choices. The last three need a
runtime API. A program may statically link its parser and dynamically
link its database driver. A fully static *executable* profile must reject
required shared dependencies. A statically linked library can still have
dependencies of its own. A sandbox policy is a separate decision.

On Linux, `tea build --lib` produces `target/build/<package>.cflib`.
A consumer can use this dependency. The module name comes from the file stem.

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
```

Tea accepts static binding, including an omitted `link`. It locks the
binary's SHA-256. Shared output is an explicit compiler operation for now.
The ELF linker handles a single self-contained x86-64 Linux PIC object,
binds internal calls locally and exports `c def` functions. An external
import or unsupported relocation fails the build. A deployed shared
dependency still needs the operating system loader.

## Smallest useful contract

`CFL1` accepts integer-only functions with zero to eight `int` arguments and
one `int` result. At least one function must be a `c def` export. Local calls,
branches, loops and recursion are allowed. Target-selected source, external
imports, globals, string storage, memory operations and runtime services
are excluded. The producer disables target-specific loop transformations.
Keep using [CIR1](../reference/ir-object.md) for modules with a bound OS
runtime. Neither encoding promises compatibility across compiler revisions.

| Field | Encoding |
|---|---|
| Header | ASCII `CFL1`, little-endian u32 FNV-1a of bytes from offset 8, little-endian u32 function count |
| Index in ordinal order | Per function, u32 little-endian body length, u8 arity, u8 name length, ASCII export name. Length zero denotes a private helper |
| Bodies | Concatenated one-function CIR `FUNS` records. Calls refer to ordinals. Private spellings, stored function names and source lines are omitted |

The [index](../../coffee/ir/src/cflib_index.cf) checks lengths, names,
duplicates and checksum. The reader still reads and checks the whole file.
Only selected bodies are decoded. A Linux static link starts at unresolved
symbols. A named JIT call starts at one export. Object output, shared output
and persistent JIT loads start at all exports. All follow transitive calls.
Validation includes the selected signatures, operand bounds, control flow
and the normal SSA verifier. Use trusted inputs. Checksums catch accidental
damage. Anyone able to use the compiler can inspect the IR.

## Provider lifetime and failure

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
built-in implementation again. A separate CIR worker returns 40 for
`scale(11)`. The native clients add 2. This probe predates the portable encoding.

## Removing build dependencies

1. Add portable ownership and layout descriptions before allowing resource
   parameters or generic bodies. Reuse the language's `interface` checks.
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
target selection and CIR. The sample grew from 5,600 to 80,107 bytes with
a full CIR runtime. The same two functions use 209 bytes in CFL1 at `-O0`.

In a control run a SysV caller linked the Microsoft-convention object
because both had the same ELF machine number. It returned **1** instead of
**42**. The producer must bind the convention to the object at build time.
A cache fingerprint alone cannot authenticate it. Repeating the experiment
with COFF and Mach-O needs matching static-input adapters. Cross-host
distribution, concurrent extraction and ABI evolution remain open.
