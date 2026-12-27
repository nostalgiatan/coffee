# Modular bootstrap

[Architecture](README.md) · [CFL2](cflib.md) · [Compiler options](../reference/cli.md)

On Linux the compiler can rebuild itself from `modules.manifest` and
one runtime `.cflib` per compilation unit in the same directory. At link
time it reads the libraries and generates native objects in memory. This
requires no Coffee sources, cache receipts, C compiler or external linker.

An unchanged source build can reuse the executable. Before skipping
the front end, the driver checks the compiler, invocation, input bytes
and failed lookups. It also verifies the distribution order, each library
and receipt, native objects and sidecars, build state and executable.
A source edit invalidates this shortcut. An unchanged executable needs
no replay layout.

During replay, the linker reads each reused object once for validation.
If its digest fails, the driver starts a fresh pass and can regenerate the
object from its verified library.

The [distribution graph](../../coffee/driver/tools/module_graph_distribution.md)
recreates object, live and code edges with only the ordered library set.
The bootstrap compares every non-runtime symbol edge with a source build.
After a joint build a [checked import view](#checked-imports) lets one
component change while other source trees are unavailable.

<a id="checked-imports"></a>

## Editing one component with other sources offline

Keep the compiler, working directory, paths, flags and local build directory
unchanged. Start from a successful joint check of a multi-file program with
source imports. Edit a function body in the entry. The following example
uses Linux and keeps the output name fixed.

```bash
mkdir -p target
build=(coffee2 main.cf -I src --modules target/units --function-units
       --static --verify --time -j 1 -o target/app)
"${build[@]}"
# Edit main.cf. Imported source files may now be offline.
"${build[@]}" --frozen-imports
# Edit an imported file. Even main.cf may now be offline.
"${build[@]}" --frozen-imports --edit-module src/math.cf
# Alternatively select recorded imports under one directory.
"${build[@]}" --frozen-imports --edit-module src/math
```

**Frozen means pinned.** Without a selector only the entry is live.
With `--edit-module PATH` the driver reads matching positive probes in
the recorded import graph. Keep the original entry argument as part of
the build identity. A directory selects recorded descendants at a path
boundary. The driver never enumerates it. A missing selection, changed
interface, unavailable selected file or stale consumer fails the build.
Unselected edits and new shadowing files are intentionally invisible.
Restore sources and run the original command to discover them.

Successful edits refresh the selected segments and retain the sealed
segments, so another package can change next. The checker infers return
origins again for changed functions. It accepts projected callers only
when the new summaries agree with the checked ones. An alias change
that would return a caller's local therefore fails even when every
parameter and return type still matches. See the [chained edit and
recovery case](../../coffee/driver/tests/test_component_origins.cf).

The [view](../../coffee/driver/src/module_view.cf) captures selected
segments before alias rewriting. It keeps actual declarations, inline
candidates, generic bodies and contextual syntax. It replaces eligible
large suites with line-preserving gaps and records their original node
counts. Its seal covers the import plan digest, declaration shape, body
keys and gap table. Binding and lexer rows use separate cache slots for
the shortened text. Entry and provider edits get separate declaration
records. Live and projected files have disjoint per-file identities even
when the source digest is the same. The driver checks live code and requires current
keys, libraries and borrow summaries before accepting any skipped body.
A declaration change in the entry or a live provider can invalidate the projection
before parsing. A stale body or ownership proof discovered later may
require another segmented parse with the missing bodies present.

Ordinary `--modules` builds and `--incremental --function-units` can
reuse projections automatically while checking live files and failed
lookups. Changed providers keep their full bodies. When all projected
bodies are live, ordinary builds can use the full suite cache. The local view **contains source fragments**. Never package it with
the manifest and libraries. The cache is trusted, private and disposable.

[Run the real driver check](../../coffee/driver/tools/check-import-view.sh)
to remove all 172 imported files from the input tree, change the usage
return code and compare the edited and restored executables against clean
outputs. The [negative cases](../../coffee/driver/tests/test_import_view.cf)
cover broken records, changed flags, a damaged CFL2 provider and stale
borrow origins.

## Reusing import discovery after an edit

After a full manifest miss, the [driver](../../coffee/driver/src/module_frontier.cf)
can try an independent `imports.plan` in the local cache. The plan includes
the invocation digest, failed lookups, source order, fixed text between
imports, names, use sites and the selected import boundary. A checksum
detects torn writes. Like the other build records, it assumes a trusted
local cache.

* Reopen each positive source and check every earlier miss. Reject a new
  shadowing file. Only apply saved conditional edits to matching bytes in
  the same build context. A changed conditional source runs selection again.
* Compare the selected prefix through the last import and scan the suffix
  for any new import line. A comment that looks like an import can cost a
  miss. Never reuse an old body. Reconstruct the physical source map and
  supply the current bytes to binding and invalidation.
* Install segments and uses only after checking the entire record. A miss
  falls back to normal discovery and its separate per-file indexes. Live
  editor buffers, external library sidecars and single-source programs
  stay on the existing path. The plan is optional and never shipped.

[Source-map tests](../../coffee/driver/tests/test_import_plan.cf) cover
alternating conditional bodies, shadowing, alias bindings, appended imports
and a checksummed run with a bad length. [API edits](../../coffee/driver/tests/test_api_frontier.md)
exercise inline and return-origin invalidation after discovery.

## Compare function boundaries after distribution

Use [the graph tool](../../coffee/driver/tools/module_graph.md) in the
original build directory with the original source paths, include order
and `--modules compiler-units --function-units`. For the copy containing
only libraries and the manifest, use `--link-modules dist` without the
split flag. The manifest already identifies the units. Count source
`unit` rows before comparing symbol edges. File counts exclude the
synthetic functions and the distribution includes two runtimes.

An earlier measurement used 160 source units and seven separate entry functions
in the split build. With both runtimes the distribution holds 169
libraries. All 3,061 source-to-source symbol rows matched the filtered
distribution. In the default build 162 libraries yielded 3,010 such rows.
Both builds restored their own executable with an empty tool search path
and the split compiler rebuilt the whole-program fixed point.

## Planning an independent build

The [graph tool](../../coffee/driver/tools/module_graph.md#component-build-plan)
can print a deterministic schedule with `--build-plan`. The [December 2026 build](validation.md) had 173 source units, 157 import components and 29
batches. A regular build produced 175 libraries including the two
runtimes. Splitting the entry added seven units. Regenerate the plan for the current checkout. The earlier split build
above had 139 object components in 17 batches. A batch lists independent components given
the selected edges. The command only prints a plan.

The combined import, cache-key and object graph now has eight package
components, 26 edges and eight sequential batches. Both layouts pass
this check. [Cycle witnesses](../../coffee/driver/tools/module_graph.md)
exposed three spelling matches between local names or methods and
unrelated declarations. Renaming them removed the reverse edges while
retaining conservative invalidation. The split plan still has eight cyclic
components at **unit** granularity. The package schedule alone cannot
replace joint type checking or prove that cached inline bodies and return
borrows are current.

An isolated experiment
on `a3a633c` removed ten frozen files for a lexer edit and twelve for a
driver edit after an initial joint check. Both binaries matched clean
builds. Extra staging and linking outweighed the savings on this sample.

Use `--contract-owner driver` with a repository-relative graph, or
`--contract-component ID` from that exact plan. With absolute inputs,
use the exact owner label, such as the absolute path to the driver source
directory. In this build the driver imports 68 bindings. It has 1,810
key witnesses and 688 object witnesses, or 1,973 and 702 with the
entry split. A [contract report](../../coffee/driver/tools/module_graph.md)
includes a sorted fingerprint of incoming requirements. Use it to
compare plans. Code reuse still needs the compiler's own checks.

[Run the component exercise](../../coffee/driver/tools/check-component-edits.md)
to edit the lexer and parser independently. With all seven other packages
offline each edit rebuilt one unit and reused 163. The expression
`10 | 7 & 6` returned 14 originally, 12 under the lexer change and 6
under the parser change. Each edited library and compiler matched a
clean build. A cold build still needs joint checking. The portable
distribution alone cannot reconstruct the private view.

## Stage zero and local edits

The [Linux seed build](../../coffee/driver/tools/build-from-seed.sh) now
uses the module set on its normal path. The seed writes a runtime library
for each source unit and the runtime. The driver generates native objects
from those bytes, links `coffee2-modular`, then runs that compiler to
produce the first whole-program generation. The final two whole-program
generations must match. On a cold build this adds a compiler build.
Keep the work directory for the edit loop.

```bash
out="$PWD/target/development"
coffee/driver/tools/build-from-seed.sh "$out" --modules-only
"$out/seed" --link-modules "$out/compiler-units" --verify -o "$out/relinked"
cmp "$out/coffee2-modular" "$out/relinked"
```

Repeat the first command after an edit. A seed change invalidates local
receipts. The short build leaves installed tools and compressed seeds
alone. Use the full build for fixed-point or release checks. A modular
and a whole-program image have different layouts, so compare like with
like. A second, relocated gate below also compares all member bytes.

## Function units

If you are editing the driver entry, try a separate development directory.

```bash
out="$PWD/target/entry"
coffee/driver/tools/build-from-seed.sh "$out" --modules-only --function-units
"$out/seed" --link-modules "$out/compiler-units" --verify -o "$out/relinked"
cmp "$out/coffee2-modular" "$out/relinked"
```

For an application, pass `--function-units` to the source build alongside
`--incremental DIR` or `--modules DIR`. With `--time` the driver reports
how many definitions it separated. Link the resulting distribution with
the ordinary `--link-modules` command. Source-free consumers need no new
flag or format. This option is unavailable with `-g`.

[The partitioner](../../coffee/driver/src/incr.cf) gives each eligible
top-level function in the entry file its own token spans and name digest.
The physical source map stays intact. The main function, types, generic
templates, globals, declarations without bodies and definitions crossing
a span boundary remain in their source unit. Imported files retain their
usual granularity. Changing the partition changes the build context.

A split function stays out of its callers even if it is small. Its signature
still participates in their keys. The ownership pass separately checks
which argument can reach a returned borrow. A changed origin can require
rechecking an unchanged caller. Interpolated expressions contribute their
appended token streams to the split function's dependencies. Tests cover
[body and signature edits, missing names, interpolation, damaged libraries
and removed definitions](../../coffee/driver/tests/test_function_units.cf).

[Timings](performance-paths.md#entry-functions) show where the extra units
pay off. There are more files to verify on a cold build. A caller may
also retain a call that would normally be inlined. Keep the normal
whole-program path for release measurements.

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

### Windows PE and macOS Mach-O

The full compiler can also package a closed application for x86-64 or
ARM64 Windows and macOS. Run on Linux with an explicit target or on
the matching host with its native compiler. Use one job on native hosts.

```bash
coffee2 main.cf -I src --modules out/units --target=aarch64-macos --no-cc -j 1 -o app
coffee2 --link-modules out/units --target=aarch64-macos --incremental out/slots -o restored
cmp app restored
```

Change both target flags to `x86_64-windows` for an x64 PE. A matching
receipt and verified inputs allow an image hit or recovery of a missing
executable. When a library changes, regenerate only stale native objects,
then run the host linker. With [`--dev-link`](compilation-sessions.md#development-linking),
both formats record physical text order and offsets. An oversized
interior function can move to the tail without shifting its neighbours.
PE also reuses verified code with unchanged bindings. Mach-O regenerates
fixups and signatures. The [host test](../../coffee/driver/tools/host-module-checks.sh)
covers a writable global accessed across units. Mach-O can resolve that
address directly within the closed image. An undefined data import still
fails. Producing the host tools themselves needs their platform bridges.

### Cross bootstrap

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
it through EOF and renames it into place. On ELF, the linker records the original and packed positions of live string
literals before compaction. Only same-length payloads can change. Verify the
live record list, lengths, terminators and the reconstructed object digest.
A change to a discarded literal, relocation or record boundary requires a
full link. A layout or image mismatch falls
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
   The `CFL2-units-2` header binds the CPU, RISC-V extensions, function
   alignment and OS. PE also records the allowed DLL set. Ordered unit
   names and digests follow. Regenerate older manifests from source. A second link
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
Ordinary edits resolve live sources. Only `--link-modules` works with
the distribution alone. Frozen entry edits also require the local cache. Digests detect accidental changes and do not authenticate
the publisher.

Use the same compiler revision and target settings for both commands.
Supported outputs are self-contained Linux static executables, Windows PE
and macOS Mach-O using the built-in linkers and their supported imports.
Debug maps, external libraries, the sandbox and other output formats are
excluded. One writer owns a build directory. Tests cover missing objects,
stale libraries, malformed manifests and changes to inlined bodies in
[the driver suite](../../coffee/driver/tests/test_unit_library.cf).
