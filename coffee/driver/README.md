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
- On Linux the driver tries the [built-in static linker](../ld/README.md) when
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
