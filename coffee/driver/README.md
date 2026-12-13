# coffee/driver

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
`coffee/driver/seed/`. It compares `gen1` with `gen2` byte for byte. If they differ,
`gen2` must reproduce itself as `gen3`. This needs no C compiler, Rust or LLVM.
The script installs `coffee2`, `tea`, `cfjit` and `cfprof` in `$W`.
It checks both seeds on x86-64 (cross-compiling for AArch64) and only the native
seed on AArch64. Add `--refresh` only to replace outdated committed seeds.

Build the [corpus checker](tools/corpus.md), [C declaration generator](../sema/README.md)
and [cross-target runner](../ir/tools/cross_cases.md) separately. The
[repository workflow](../../CLAUDE.md) places all three in the same work directory.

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
- `--emit-cir` writes a [portable IR object](../../docs/reference/ir-object.md).
  `--emit-obj` stops at a native object. The Linux backends emit ELF for x86-64,
  AArch64 and RV64. `--target=x86_64-windows` emits COFF and uses MinGW-w64 to link.
- For the three Linux object backends the driver tries the [built-in static linker](../ld/README.md) when
  the bundled runtime and available objects or archives cover the imports.
  `--static` requires a static link. `--dynamic` skips automatic static linking.
  Dynamic linking normally uses `cc`. On x86-64 Linux, `--no-cc` or a missing `cc`
  selects the built-in dynamic linker when a dynamic link is needed.
- libc and libm declarations are bundled. For `from mylib import f of c`, put
  `mylib.cfc` beside the entry file, in an `-I` directory or in either one's `lib/`
  subdirectory. A matching `mylib.o` or `libmylib.a` can supply the implementation.
  `--have-c` exports C declarations for `c def` functions.

See the [CLI reference](../../docs/reference/cli.md) for incremental builds, debug
information, verification and output names. The driver reads arguments from
`/proc/self/cmdline`.

## Experimental Linux executables

Use the full target name `loongarch64-linux`, `ppc64le-linux` or `mips64el-linux`.
For example, `coffee2 input.cf --target=ppc64le-linux -O1 -o app` produces a
static ELF executable for `qemu-ppc64le ./app`. A parameterless `main` can call
other scalar functions in the module, including recursive functions.

After expansion and specialization, [scalar.cf](src/scalar.cf) checks the SSA
and writes the executable directly. `--static` is optional. `--emit-ir` prints
the SSA and `--emit-flat` stops before lowering. The driver rejects object,
CIR, incremental, dynamic and sandbox builds. No runtime or linker is involved.

The [Coffee regression](tests/test_scalar_targets.cf) passed 60 QEMU runs and
54 rejection checks across the three targets. Put the compiler under test on
`PATH` as `coffee2` and check the run log for skipped emulators. See the
[commands, limits and roadmap](../../docs/architecture/targets.md).

## Reusing the parsed program

[Incremental builds](INCREMENTAL.md) validate the static build manifest before
expansion. On a miss the driver can reuse import indexes and validated
return-borrow summaries. Changes to a reference source recheck transitive
callers even if their machine code is current. See the
[incremental ownership tests](tests/test_incremental_origins.cf).

The driver parses the resolved program once. The module resolver returns its
tokens when their offsets still match the text. The driver renames colliding
local classes and specializes [JSON calls](JSON_DECODE.md) on that tree.
Only `--emit-flat` renders those edits back into text.

Native and CIR builds append generated declarations before hoisting local
classes. Incremental builds keep their separate runtime objects. With
`--time`, `rename` includes the initial parse and specialization. In ordinary
native builds `object` includes runtime insertion, checks, lowering,
optimization and machine code. `link` includes writing the object and building
the separate static C runtime when needed.

[test_parse_reuse.cf](tests/test_parse_reuse.cf) checks the original argument
nodes, line mapping, runtime selection, native execution, flat output, cold
and warm incremental builds and CIR execution. Put the driver under test and
`cfjit` on PATH.
