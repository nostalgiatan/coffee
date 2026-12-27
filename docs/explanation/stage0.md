<a id="为什么用固定点检查自举以及第一代为什么退出"></a>

# Bootstrapping Coffee without the Rust compiler

[简体中文](stage0.zh-CN.md)

Coffee's first compiler was written in Rust and generated code through
LLVM. Its successor, the [self-hosted compiler](../../coffee/), is written
in Coffee and compiles its own source. It's the only compiler in the
current tree. You can still browse [the last Rust compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38) in the project history.

<a id="固定点检查在证明什么"></a>

## What the fixed-point check proves

A compiler reaches a *fixed point* when rebuilding it with itself produces
a byte-for-byte identical executable. To build Coffee and check for a
fixed point, run this command from the repository root.

```bash
coffee/driver/tools/build-from-seed.sh target/coffee-seed
```

The [build script](../../coffee/driver/tools/build-from-seed.sh)
unpacks a statically linked compiler called the *seed* from the
[seed directory](../../coffee/driver/seed/). It selects the executable
for the Linux host, either x86-64 or AArch64. The build requires no
system C compiler, Rust or LLVM.

1. The seed builds `coffee2-modular` via [runtime CFL2 units](../architecture/modular-bootstrap.md).
   That compiler builds `gen1` in whole-program mode. These two link layouts
   can differ, so byte comparison starts with `gen1`.
2. `gen1` compiles the same sources into `gen2`. If the two executables
   match byte for byte, the script copies `gen1` to
   `target/coffee-seed/coffee2`.
3. If they differ, `gen2` compiles the same sources once more into
   `gen3`. If `gen2` and `gen3` match, the script copies `gen2` to
   `target/coffee-seed/coffee2`. If they differ, the build fails.

The extra round lets an older seed build a compiler whose code generation
has changed. A match shows that the compiler can reproduce its own
executable. Two generations can still miscompile the same construct in
exactly the same way. Separate tests check the code the compiler produces.

<a id="第一代怎么退出的"></a>

## How Coffee retired the Rust compiler

1. **Freeze development.** Work on the Rust compiler was limited to fixes
   needed to keep builds and tests running.
2. **Commit a seed.** At the time, the project stored an object file from
   a fixed-point build in `coffee/driver/seed/`. The build script used
   the system `cc` to link it. That compiler could then build the Coffee
   sources without Rust or LLVM.
3. **Port the tools and tests.** The project implemented the test runner
   and build tool, `tea`, in Coffee. It also ported 1,023 compiler test
   cases from the Rust integration suite to
   [`coffee/compat`](../../coffee/compat/README.md).
4. **Archive the original compiler.** The project tagged the last Rust
   version as `rust-stage0-final` and removed its sources, tests and
   `Cargo.toml` from the main tree.

<a id="第一代有而现在没有的功能"></a>

## What changed for users of the Rust compiler?

The port omitted several features of the Rust compiler. Restoring them
would require new implementations in Coffee or Tea. Here are the current
options for each workflow.

- **C libraries.** The dependency graph and automatic generation under
  `[dependencies.c_libraries]` are no longer available. Use `-c` to
  generate a `.cfc` file from a C header and `--have-c` to generate
  a `.h` file for functions defined with `c def`. See
  [Link a C library](../how-to/link-a-c-library.md).
- **Packages.** The port left out `coffee fetch`, `[dependencies.packages]`
  and the embedded standard library. Supply dependencies locally. Declare
  local packages in the `[dependencies]` table of
  [Tea's `coffee.toml`](../reference/tea.md#local-dependencies-and-tea-deps)
  or add search directories with `-I` or `include`.
- **Standard library.** [`tea std install`](../reference/tea-std-install.md)
  requires a local source directory and a new destination directory.
  The compiler also looks for `library/std/src` under the current working
  directory. A direct call to `print(...)` can load the library on demand
  if `print` is unbound. Import other names explicitly as described in
  [Module imports](../../SYNTAX.md#module-imports).
- **Compiler options.** The current compiler omits `--static-lib`, `--jit`,
  `--emit-llvm`, `--emit-bc`, `--emit-ast` and `--show-memory`. For
  just-in-time execution, [`tea jit`](../reference/tea.md#tea-jit) uses
  `coffee2 --emit-lib=runtime` to build a `.cflib` for the target OS and
  passes it to `cfjit`. Use `--emit-lib` to package self-contained integer
  functions in a [portable library](../architecture/cflib.md). The default names are
  `foo.cflib` and `foo.runtime.<cpu>-<os>.cflib`. The CFL2 header identifies
  the library type.
- **Runtime checks.** The compiler emits no checks for arithmetic overflow
  or division by zero. Out-of-bounds indexing still traps.
- **Project commands.** Tea now handles the project workflows formerly
  available through `coffee run` and `coffee test`. Use `tea run`,
  `tea test` and `tea build`.

<a id="相关"></a>

## See also

- [Build the self-hosted compiler](../how-to/build-the-compiler.md)
