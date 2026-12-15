# Modular bootstrap

[Architecture](README.md) · [CFL2](cflib.md) · [Compiler options](../reference/cli.md)

A Linux compiler can now rebuild itself from a directory containing
`modules.manifest` and one runtime `.cflib` per compilation unit. The
link step reads the libraries and generates the native objects in memory.
It needs no Coffee sources, cache receipts, C compiler or external linker.

The same source build can now return a manifest hit. Before skipping
the front end, the driver checks the compiler and invocation, input bytes,
unsuccessful lookups, ordered distribution, each library and its receipt,
native objects and sidecars, build state and the executable. Editing a
source invalidates this shortcut. During replay each reused object is
read once for validation before linking. If a digest fails, the driver
starts a fresh pass and can regenerate that object from its verified library.
The optional replay layout is unnecessary for an unchanged executable.

The [distribution graph](../../coffee/driver/tools/module_graph_distribution.md)
recreates object, live and code edges with only the ordered library set.
The bootstrap compares every non-runtime symbol edge with a source build.
Source imports and type references still require compiler inputs.

## Reproduce it

Run in the repository root with a full Linux toolchain built from the same
revision. Keep all work files on disk.

```bash
tools="$PWD/target/bin"
mkdir -p "$tools"
export TMPDIR="$tools" TMP="$tools" TEMP="$tools"
coffee/driver/tools/build-from-seed.sh "$tools"
coffee/driver/tools/modular-bootstrap.sh "$tools/coffee2" target/self
```

The [gate](../../coffee/driver/tools/modular-bootstrap.sh) uses an empty
command search path for every compiler invocation. It copies only the
libraries and manifest to a new directory. It compares the direct build,
the relocated link and the next generation of the modular compiler byte for
byte. It also compares the two manifests and each library. Finally, the
modular compiler must reproduce the ordinary whole-program compiler.

For a self-contained application, build and relink with the same target.

```bash
coffee2 main.cf -I src --modules target/units --verify -o target/app
coffee2 --link-modules target/units --verify -o target/restored
cmp target/app target/restored
coffee2 --link-modules target/units --incremental target/native -o target/replay
cmp target/app target/replay
```

On Linux x86-64 with QEMU user mode installed, run
[`coffee/driver/tools/cross-modular-bootstrap.sh`](../../coffee/driver/tools/cross-modular-bootstrap.sh)
with the same compiler path and a work directory. It creates independent
AArch64 and RV64 distributions. For each target the guest compiler
relinks its own distribution and the test compares it with the host link.
It also exercises wrong-target and missing-library errors.

Use a fresh directory for a distribution. Copy `modules.manifest` and its
`.cflib` files. A build directory may contain old, unreferenced units after a
source is removed. Only manifest members participate in the link.

With `--incremental`, each logical unit has one replaceable `.native` slot.
It contains the native object, a key and a checksum. The key includes the
compiler, target header, command line and library digest. Repeating the same
command checks the manifest, every library, each slot and the executable.
The [digest reader](../../coffee/driver/src/cache_bytes.cf) shares one 16 KiB
buffer across the scan and resets both hash lanes per file. For a newly
generated slot it snapshots the raw digest, extends the same stream with
the key, then extends it with the seal. The [reference test](../../coffee/driver/tests/test_cache_bytes.cf)
compares the bytes and all three receipt fields to independent full hashes.
A sealed `units.link` receipt records the input digests, native object
digests, output digest and optional ELF layout. One replaceable `units.image`
allows a missing executable to be restored after checking its bytes. A
[compatible edit](../../coffee/driver/tests/test_unit_relink.md) can replay
against either image. For [multiple changed objects](../../coffee/driver/tests/test_unit_relink_many.md)
one ordered pass checks every layout row and reconstructs each prior object
digest. The driver stages the entire result in the output directory, checks
it through EOF and renames it into place. A layout or image mismatch falls
back to a full link. Multi-object publication requires a writable directory.
A damaged slot needs code generation only for that unit. A changed library without an updated manifest fails even
on a warm cache. Use `--time` on both invocations to see which path ran.

## Where the boundary falls

1. The [incremental driver](../../coffee/driver/src/incr.cf) resolves source
   imports, checks types and ownership and computes the interface and body
   keys. Generic instantiations and synthesized cleanup routines keep their
   unit-specific names. A global has storage in its declaring unit. The entry
   initializes globals in the original order. An external body used for inlining stays in its
   defining unit. Its contents still affect the caller's build key.
2. [Each unit](../../coffee/driver/src/unit_library.cf) stores optimized
   functions, names, representation layouts, literals and globals with the
   existing [runtime codec](../../coffee/ir/src/cflib.cf). Generation reads
   those bytes back. The formatting and minimal system runtimes are units
   too. Native objects can be removed and re-created without lowering.
3. The local `.cflib.key` receipt binds the source key to the library digest
   and the formatting-runtime flag. The native receipt uses a digest of this
   record. Damage to a library forces a rebuild from source. Damage to an
   object only requires another machine-code pass. Static source builds and source-free links can both replay several changed
   objects. Every input must pass the layout and digest checks before any
   output changes. A failed check falls back to a full link.
4. After a successful link the driver publishes a sealed `modules.manifest`.
   It records the target CPU, RISC-V extensions and function alignment,
   followed by each unit's name and digest in link order. A second link
   validates the header, names, digests and CFL2 records before writing
   output. It never looks up source paths or executes commands from a file.

Use the [module graph tool](../../coffee/driver/tools/module_graph.md) to
inspect the actual import and relocation edges. The bootstrap checks that
the eight compiler packages have no cycles in source imports, emitted object
references or reachable code and data. This check allows cycles among files
within a package and reports conservative cache dependencies separately.

## Scope

This is a closed, trusted set for a single program. The public
[portable ABI](cflib.md#smallest-useful-contract) governs standalone
libraries imported by other source programs. A unit can use rich internal
types because every caller and callee was checked together. A single
unit does not give an unrelated program a source-level interface.
The build still resolves sources on edits. The source-free operation is
`--link-modules`. Digests detect accidental changes and do not authenticate
the publisher.

Use the same compiler revision and target settings for both commands.
The first implementation covers self-contained Linux static executables.
Debug maps, external libraries, the sandbox and other output formats are
excluded. One writer owns a build directory. Tests cover missing objects,
stale libraries, malformed manifests and changes to inlined bodies in
[the driver suite](../../coffee/driver/tests/test_unit_library.cf).
