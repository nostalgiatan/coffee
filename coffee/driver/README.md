# coffee/driver

## Linux build sessions

```sh
printf BBQ | coffee2 --session main.cf --incremental target/objects --function-units -j 1 --verify -o app
```

The two B requests each start a build. Q ends the session. For valid input,
the driver writes `R00` to stdout. Pass `--session` first. Sessions require
a static Linux source build, the built-in linker and a private writable cache.
For projects, see [Tea](../tea/README.md#linux-build-sessions).
Read one byte per message and keep draining diagnostics from stderr.

| Input | Reply on stdout |
| --- | --- |
| Start | `R` when the transport is ready. The first build checks the options. |
| `B` | `0` after success, `1` after failure. Check **each** reply. |
| `Q` or EOF | EOF after shutdown. Process exit alone does not indicate build success. |

Use one writer per output and cache. Edit inputs between completed
requests. Restart to change the configuration. Concurrent edits, mid-build
cancellation, `--modules`, debug output and external linking are outside
the protocol. A failed build discards the retained import prefix.
See [how reuse works](../../docs/architecture/compilation-sessions.md).
The `--time` lines `signatures` and `typed bodies` count declaration
and body ranges separately. `local AST` counts ranges checked on a
private tree. `body symbols` totals the [selected rows](src/module_environment.cf)
across these checks. The same declaration can appear in several ranges.
Restored ranges skip that work. [Replay checks](tools/check-local-semantics.sh)
exercise methods, implicit borrows and generic destructor invalidation. [Local type records](../../docs/architecture/compilation-sessions.md#type-records)
can survive symbol renumbering. Only the manifest and its libraries
are required for a source-free link.

```sh
SESSION_EDITS=1000 bash coffee/driver/tools/check-session.sh target/coffee-seed/coffee2 target/check
bash coffee/driver/tools/measure-session.sh target/coffee-seed/coffee2 target/measure 30
```

## Diagnostics and development linking

Use [`--diagnostics=json`](../../docs/reference/cli.md#source-diagnostics)
for source findings. [`--dev-link`](../../docs/architecture/compilation-sessions.md#development-linking)
selects development layouts. Leave it off when producing a compact distribution.
The [module repair](tools/check-module-repair.sh) and [loan cycle](tools/check-loan-cycles.sh)
checks take an absolute compiler path and a scratch directory.

## Driver overview

[Portable libraries](../../docs/architecture/cflib.md) let the full driver
produce an indexed `.cflib`, extract C declarations and generate native
objects or a Linux shared library for x86-64, AArch64 or RV64. Read,
modify or transfer [nested class instances](tests/portable/parcels.cf) without
sharing the producer source. The consuming target inserts cleanup. See
[the end-to-end check](tools/check-cflib.sh).

[Native declaration files](src/static_cfc.cf) use a regular-file check on
the host. Linux uses `statx`. The Mac adapter opens a readable file in
nonblocking mode, checks its type and closes it. Neither needs a shell.
Windows accepts directories for C declarations and rejects file-valued
`-I name.cfc`. A `.cflib` input follows a separate path.

[coffee2](src/main.cf) runs the self-hosted compiler on one entry file.
[tea](../tea/README.md) reads project settings from `coffee.toml` and invokes the compiler.

## Bootstrap on Linux

From the repository root, use a work directory on the project disk.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
(cd coffee/driver && tea test --compiler "$W/coffee2" -j 1)
```

[The bootstrap](tools/build-from-seed.sh) unpacks the x86-64 or AArch64 seed from
`coffee/driver/seed/`. Stage zero builds `coffee2-modular` from `compiler-units/*.cflib`.
For local compiler edits, run `coffee/driver/tools/build-from-seed.sh "$W" --modules-only`
again with the same directory. Add [`--function-units`](../../docs/architecture/modular-bootstrap.md#function-units)
when iterating on the entry file. Keep a separate cache for that mode.
A matching `--modules` build can also [pin checked imports](../../docs/architecture/modular-bootstrap.md#checked-imports)
for edits to the entry or to a selected provider. Add `--frozen-imports --edit-module PATH` to read only one recorded file or directory. See the [entry check](tools/check-import-view.sh) and the [lexer and parser checks](tools/check-component-edits.md).
A full build uses the file-based modular compiler to produce
`gen1`. It compares `gen1` with `gen2` byte for byte. If they differ,
`gen2` must reproduce itself as `gen3`. This needs no C compiler, Rust or LLVM.
The script installs `coffee2`, `tea`, [`cflsp`](../lsp/README.md), `cfjit` and `cfprof` in `$W`.
[Packaging](tools/package.sh) copies the library without `target` or `.git`
directories. A [local standard library snapshot](../../docs/reference/tea-std-install.md)
can be installed from the extracted `library/std` directory.
It checks both seeds on x86-64 (cross-compiling for AArch64) and only the native
seed on AArch64. Add `--refresh` only to replace outdated committed seeds.

Build the [corpus checker](tools/corpus.md), [C declaration generator](../sema/README.md)
and [cross-target runner](../ir/tools/cross_cases.md) separately. The
[repository workflow](../../DEVELOPMENT.md) places all three in the same work directory.

## Bootstrap from binary modules

Run `coffee/driver/tools/modular-bootstrap.sh "$W/coffee2" target/self`
from the repository root. It checks a relocated link with only the
`.cflib` files and `modules.manifest`, then reproduces both compiler builds.
See the [module boundary and invalidation rules](../../docs/architecture/modular-bootstrap.md).

## Compile a program

```text
coffee2 input.cf [-o output] [-I dir]... [-O0|-O1|-O2|-O3] [--target=TARGET]
coffee2 -c header.h [-o output.cfc]
```

- Use `from module import f, g as alias`, `from module import *` or `import module as m`.
  The driver expands each file once and resolves file-local names before parsing.
  `--emit-flat` shows the resulting source, including C imports such as
  `from libc import write of c`. See [module lookup](MODULES.md) and
  [source locations in diagnostics](DIAGNOSTICS.md).
- `--emit-lib` publishes a [portable library](../../docs/architecture/cflib.md).
  `--emit-lib=runtime` writes a [CFL2 module for the selected runtime](../../docs/reference/ir-object.md).
  Both replace the final `.cf` with `.cflib`. Use separate paths to keep both.
  `--emit-obj` stops at a native object. Linux targets emit ELF, including the
  [restricted scalar objects](../../docs/architecture/scalar-objects.md) described below.
  `--target=x86_64-windows` emits COFF and links supported console programs internally.
- On x86-64, AArch64 and RV64 Linux the driver tries the [built-in static linker](../ld/README.md) when
  the bundled runtime and available objects or archives cover the imports.
  `--static` requires a static link. `--dynamic` skips automatic static linking.
  Dynamic linking normally uses `cc`. On all three Linux targets, `--no-cc` or a missing `cc`
  selects the built-in dynamic linker when a dynamic link is needed.
- libc and libm declarations are bundled. For `from mylib import f of c`, put
  `mylib.cfc` beside the entry file, in an `-I` directory or in either one's `lib/`
  subdirectory. A matching `mylib.o` or `libmylib.a` can supply the implementation.
  `--have-c` exports C declarations for `c def` functions.

See the [CLI reference](../../docs/reference/cli.md) for incremental builds, debug
information, verification and output names. The Linux driver reads arguments from
`/proc/self/cmdline`.

## Windows x86-64 preview

The [Win64 build](tools/build-win64.sh) uses the same compiler entry point and
[Coffee host adapters](../platform/windows/builtin/driver_host.cf). The driver and file adapter link with Coffee’s built-in PE linker. `coffee2.exe`
defaults to a Win64 console executable (`a.exe`). Use `--emit-obj`,
`--emit-lib=runtime` or `--emit-flat` to stop earlier. The [PE linker](../ld/src/pe.cf)
accepts several same-target Coffee objects with `--link-objects --no-cc`.
A source build supports selected CRT, Kernel32 and
Shell32 imports and the `cfjit.dll` API. Use `-I` for directories. For closed
native applications, `--incremental DIR` uses the same single-process cache
and built-in linker as `--modules DIR` on Windows and macOS. Header
generation and parallel workers remain Linux features. The
[SDK](../platform/windows/README.md) includes Tea, cflsp, the JIT executable,
DLL and two host examples.

## Experimental Linux executables and objects

Use the full name `loongarch64-linux`, `ppc64le-linux` or `mips64el-linux`.
After expansion and specialization, [scalar.cf](src/scalar.cf) checks the SSA.
Use `--emit-ir` to inspect it or `--emit-flat` alone to stop before lowering.

For Wasm modules and macOS, Windows ARM64, FreeBSD or freestanding objects, see [portable targets](../../docs/reference/portable-targets.md).

By default, `coffee2 input.cf --target=ppc64le-linux -O1 -j 1 -o app` writes a
static ELF64 executable (`ET_EXEC`) for `qemu-ppc64le ./app`. A parameterless
`main` can call other scalar functions in the module, including recursive
functions. External calls are rejected. `--static` is optional.

With `--emit-obj`, [scalar_object.cf](src/scalar_object.cf) writes a relocatable
ELF64 object (`ET_REL`) and stops. The default output for `input.cf` is
`input.cf.o`. Compile the caller and library separately as in the
[separate compilation example](../../docs/architecture/scalar-objects.md#如何分开编译).

- Ordinary Coffee imports still expand into one module. For a separate
  definition, use `from calc import twice of c` with a matching fixed-arity
  declaration in a user-supplied `calc.cfc`. All arguments and the result
  must be 64-bit integers. The linker resolves names without checking types.
- Every function in the object must have `I64` parameters and an `I64` result.
  Global data, built-in library calls, `cf_syscall` and varargs are rejected.
  Only an object with `main` defines the reserved `_start` stub. Link exactly
  one such object. Library objects can omit `main`.
- Do not combine `--emit-obj` with `--static`, `--emit-flat` or `--align`.
  Neither path supports CFL2, incremental builds, dynamic linking, the
  Coffee runtime, JIT or sandboxing. See the [CLI limits](../../docs/reference/cli.md#实验标量目标).

The [direct executable regression](tests/test_scalar_targets.cf) passed 60
QEMU runs and 54 rejection checks. The [object tests](tests/test_scalar_objects.cf)
link both input orders with the built-in linker and independently with LLD.
All 24 QEMU runs exited with status 60. On Linux, run
`coffee2 --target=ppc64le-linux --link-objects client.o calc.o -o app`
with objects for that CPU. Coffee requires no LLVM installation. Put the
compiler under test on `PATH` as `coffee2` and check the logs for `SKIP`
when LLD or an emulator is missing. See the [acceptance notes](../../docs/architecture/targets.md).

## Reusing the parsed program

[Incremental builds](INCREMENTAL.md) validate the build manifest before
reading module fragments. On a miss the driver can reuse import indexes, [tokens from
complete spans](src/module_tokens_cache.cf), declaration positions, alias
rewrites and validated return-borrow summaries. It may omit unchanged
[function and method bodies](src/incr_parse.cf) during parsing. Methods
must belong directly to a plain `class Name:` declaration. A missing object reopens its physical owner. Return-source edits reopen
needed reverse imports before inference. Unusable ownership evidence disables
omissions before parsing. The full declaration environment still governs
whether a proof can be reused. Changes to a reference source
recheck transitive callers even if their machine code is current. See the
[ownership tests](tests/test_incremental_origins.cf). Static builds can
also [reuse a verified ELF layout](../ld/src/relink.cf) across code and
same-length live string edits. The [restoration regression](tests/test_restore.cf)
checks that omitting a later function never changes storage in an earlier method.
[Closed application modules](../../docs/architecture/modular-bootstrap.md)
also support PE and Mach-O, with validated native slots and fresh layout on edits.

A [source fragment](src/module_source.cf) owns the text and tokens between
two import boundaries. The [parser](src/module_trees.cf) builds local ASTs
and [relocates their indices](../parser/src/module_nodes.cf) into the
request's compact program for semantic checks and IR. Async expansion,
frame imports and cross-fragment continuations can need the surrounding
cursor. The driver renames colliding local classes and specializes
[JSON calls](JSON_DECODE.md) on that program. Only `--emit-flat` requests
the joined text from the compiler CLI.

The [incremental front end](src/incr_own.cf) collects exports by source
range and publishes them in declaration order. On Linux, `-j` also limits
the number of active ranges checked concurrently by
[`module_ownership`](src/module_loans.cf). Sessions remain serial.
With `--time`, `loan units` shows reporting ranges, total waves including
reporting, and peak workers including the parent. An incomplete wave
fails the build. [Selected IR units](../ir/src/unit_input.cf) own their
semantic tables but share the read-only program AST and address facts.
The driver still coordinates final assembly.

Native and CFL2 builds append generated declarations before hoisting local
classes. Incremental builds keep their separate runtime objects. With
`--time`, source builds separate `cache probe`, `suite cache`, `imports`,
`diagnostics`, `parse`, `rename`, `specialize` and `incr setup` when applicable.
A session reports `session: reused` when it reuses bindings. For example,
`module AST: 1 parsed, 1 reused, 0 context, 0 flat bytes` means one newly
parsed fragment, one retained tree and no shared-cursor work. The last
field measures joined source text. [Boundary tests](tools/check-module-boundaries.sh)
cover lexical state, decorators and selective provider invalidation. The packed program still takes space.
[Check continuous edits](tools/check-module-edits.sh) against clean builds
with `bash coffee/driver/tools/check-module-edits.sh "$PWD/coffee2" target/edits`.
A manifest hit can finish before parsing. In ordinary
native builds the indented rows `sema`, `types`, `own`, `lower`, `optimize`,
`codegen` and `encode` break down the `object` total. The first includes
format helper insertion and class hoisting. The last includes final object
encoding and temporary storage cleanup. `link` includes writing the object and building
the separate static C runtime when needed.

[test_parse_reuse.cf](tests/test_parse_reuse.cf) checks the original argument
nodes, line mapping, runtime selection, native execution, flat output, cold
and warm incremental builds and CFL2 execution. Put the driver under test and
`cfjit` on PATH.
