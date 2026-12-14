# How should native Coffee libraries compose?

[简体中文](cflib.zh-CN.md) · [Architecture](README.md) · **Design proposal**

A host that needs one function should be able to link one implementation
without a registry, the whole compiler, or a JIT. An editor should be able to
explain that call without running the producer's code. Start with a directory
named `scale.cflib`. Decide on an archive encoding after two independent
producers and a reader agree on the selection rules. The current compiler
accepts the selected `.cfc` and its sibling object. Direct `.cflib` input
is still a proposal.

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

Proposed syntax for a direct dependency, **not accepted by Tea today**.

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
```

Changing `static` to `shared` should leave source imports and public types
unchanged. Start with an explicit choice. Never substitute a shared
library, source build or JIT when a requested static member is absent.
For runtime choice, expose a typed instance with a factory. A missing
optional implementation is then a recoverable error the application can
handle. Keep library selection out of `when` branches in application code.

## Smallest useful contract

```text
scale.cflib/
  manifest.toml
  api/scale.cfc
  native/x86_64-linux/libscale.a
  native/x86_64-linux/libscale.so  optional
  native/aarch64-linux/scale.o
  native/riscv64-linux/scale.o
  jit/linux/scale.cir            optional
```

- The manifest identifies the schema, module, version, required modules,
  declaration digest and member digests. Each native member records the
  canonical target, CPU extensions, object format, calling convention,
  feature set, runtime requirements and declaration digest it implements.
  Record the producer too. Hashing bytes cannot prove a producer's claims.
- Begin with fixed C signatures such as `c def scale(v: int) -> int:`.
  Specify buffer lengths, who owns returned storage and how to release it.
  Keep generics, class layout and compiler-private calling conventions out
  of the stable boundary. A future typed interface needs its own version.
- A static member supplies an object or indexed archive. A shared member
  records the loader identity, runtime files, required system libraries,
  link input (including a Windows import library if required) and optional
  query symbol. One shared library may support both startup and explicit
  loading. Each mode must be advertised. CIR requires explicit selection,
  compatible encoding, runtime and resolved host imports.

Keep package version, public interface digest, ABI major and implementation
digest separate. A target descriptor includes OS, machine, format, pointer
width, byte order, calling convention, ISA minimum and runtime ABI. Match
a complete key, including enabled features that affect ABI. Keep private
build flags in the artifact identity. Do not infer an ABI from a filename.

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

1. Tea resolves a local dependency graph for the requested configuration,
   detects cycles, pins the selected interface and member digests in the
   lock and requires one exact match. Prefer a small single-target bundle
   by default. A distribution can include more members for offline builds.
2. Check the table, lengths, digests, duplicate keys, object headers and
   ABI before returning any bytes. Reject absolute paths and traversal.
   Stage an immutable directory per digest and publish it atomically.
   The LSP needs only the interface. A private implementation change
   invalidates the link but should leave dependent type checks reusable.
3. The driver passes the exact selected member and its transitive
   dependencies to the relevant linker. A shared link records a loader
   identity. Deployment must also supply the intended file. A build lock
   alone does not pin the loader's search result. The existing Linux
   static path accepts this selected representation.

```coffee
from scale import scale of c

def main() -> int:
    return scale(11) + 2
```

```sh
# out contains the selected scale.cfc alongside scale.o
coffee2 client.cf --target=aarch64-linux -I out/scale.cfc -o client
```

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
`--no-cc` links the dynamic client. The system compiler currently builds
the shared library and the C table adapter. A [C host](examples/cflib/host.c)
uses the linked and loaded providers together, rejects a mismatched ABI
and an oversized table request, closes the loaded handle and calls the
built-in implementation again. A separate CIR worker returns 40 for
`scale(11)`. The native clients add 2. The probe bypasses the proposed
manifest entirely.

## Removing build dependencies

1. Finish the static resolver on Linux with an explicit interface,
   exact object selection, negative ABI tests and no installed compiler
   needed by the resulting program. Keep the C adapter as an ABI oracle.
2. Emit the same table directly in Coffee. Add shared-library output and
   loader adapters per platform. Check writable Mach-O data and imported
   functions separately. A built-in linker can remove the SDK build step
   while retaining the operating system's loader and libraries.
3. Share layout decisions with ELF, PE and Mach-O, then validate incremental
   replay against a fresh link per format. Reject stale imports or addresses.
   For portable workers, define resource and host-access policies separately
   from fault recovery. Keep untrusted native code outside this experiment.

## What the prototype changed

A local Coffee experiment packed the declaration and four Linux ELF variants.
The x86-64 SysV and Microsoft conventions, AArch64 and RV64 clients all
returned 42. The latter two ran under QEMU. A separate JIT call returned
40. Fifteen negative cases covered invalid members, declarations, digests,
target selection and CIR. The sample grew from 5,600 to 80,107 bytes with
CIR, a reason to keep it optional.

In a control run a SysV caller linked the Microsoft-convention object
because both had the same ELF machine number. It returned **1** instead of
**42**. The producer must bind the convention to the object at build time.
A cache fingerprint alone cannot authenticate it. Repeating the experiment
with COFF and Mach-O needs matching static-input adapters. Cross-host
distribution, concurrent extraction and ABI evolution remain open.
