# How should native Coffee libraries compose?

[简体中文](cflib.zh-CN.md) · [Architecture](README.md) · **Design proposal**

A host that needs one function should be able to link one implementation
without a registry, the whole compiler, or a JIT. An editor should be able to
explain that call without running the producer's code. Start with a directory
named `scale.cflib`. Decide on an archive encoding after two independent
producers and a reader agree on the selection rules. The current compiler
accepts the selected `.cfc` and its sibling object. Direct `.cflib` input
is still a proposal.

## Smallest useful contract

```text
scale.cflib/
  manifest.toml
  api/scale.cfc
  native/x86_64-linux/scale.o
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
- A member supplies one relocatable object or indexed archive. CIR is
  optional and requires explicit JIT selection, compatible encoding,
  runtime and resolved host imports. A missing native member is an error.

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
3. The driver supplies declarations and ordinary objects to the existing
   linkers. Today the Linux path already accepts this selected representation.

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
