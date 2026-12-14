<a id="编译流水线参考"></a>

# Compiler pipeline reference

[简体中文](pipeline.zh-CN.md)

The [compiler driver](../../coffee/driver/src/main.cf) parses the command
line, selects a target and coordinates the build. The table follows a
`.cf` file through a typical native build. Paths are relative to
`coffee/`. Header conversion takes a separate path through
`driver/src/cheader.cf`. Run `coffee2 -c header.h` to generate a `.cfc` file.

For the design, dependencies and validation of work on parallel compilation,
see the [architecture roadmap](../architecture/README.md).

| Stage | Implementation | What happens |
|---|---|---|
| Incremental build check | `driver/src/incr_hit.cf` | After reading the entry file and processing C options, `incremental_hit` checks the build manifest. A hit ends the build before import expansion. |
| Import expansion | `driver/src/flat.cf`, `module_parse.cf`, `module_import.cf`, `module_scope.cf` | The driver collects dependencies by normalized path, gathers C declarations and linker inputs, and maps lines back to their source files. Once the graph is complete, it binds imported names and aliases. |
| Lexing and parsing | `lexer/`, `parser/`, `ir/src/drive.cf` | `parse_flattened` reuses tokens that match the expanded text, including tokens whose positions the driver could adjust after renaming. If the token stream is missing or stale, it lexes the text before parsing. |
| Renaming and generated declarations | `driver/src/nested.cf`, `json_decode.cf`, `ir/src/drive.cf` | `specialize_calls` updates name tokens for nested classes and rewrites JSON calls in the syntax tree. During compilation, `append_items` parses just the new decoders. For `--emit-flat`, the driver applies edits in source order and writes the resulting text. |
| Name resolution | `sema/` | The front end registers the module and user-supplied C declarations, checks scopes and names, and reports unused variables. |
| Type checking | `types/` | The type checker declares and checks types, records expression types and storage requirements, and indexes the module's top-level functions for use during lowering. |
| Ownership | `own/` | Using the tree and type information, the ownership checker tracks moves, borrows, scope exits and reference lifetimes. In the same pass it records which values have their addresses taken directly. |
| IR generation | `ir/src/drive.cf`, `lower.cf` | `prepare_ast` runs name, type and ownership checks on the same tree and collects diagnostics. `lower_prepared` uses the address information to lower the program or a selected unit into SSA form with block parameters. It also handles generic instances and generates drop and clone functions. |
| Optimization | `ir/src/opt.cf`, `opt_*.cf`, `modopt.cf` | For each unit, the optimizer starts at local functions and follows calls, drops and clones to find candidates in other units. It uses the call graph for inlining, escape analysis and private storage elimination. Before vectorization it tries to fuse four columns of an integer matrix product. The default is `-O1`. Use `-O0` for comparison. |
| Machine code and object files | `ir/src/target.cf`, `gen*.cf`, `asm*.cf`, `elf.cf`, `coff.cf` | The backend emits machine code and relocations in ELF64 objects for x86-64, AArch64 and RV64 Linux, or COFF objects for x86-64 Windows. |
| Runtime and linking | `driver/src/static_link.cf`, `ld/`, `rt/` | For objects marked with `.cf_gc1`, the built-in static linker can discard unreachable data and compact the rest. It keeps all data from unmarked objects. External linkers apply their own rules. |

The driver prepares the abstract syntax tree (`Ast`). Whole-program native
builds and object output use `build_ast`. A runtime library uses
`build_runtime_lib_ast`. Both add number formatting helpers as needed.
The Linux runtime profile retains only reachable implicit helper bodies.
`build_portable_ast` produces the portable profile without an OS runtime.
Incremental builds use `build_incremental` and cache runtime objects separately.

<a id="实验目标的两种-elf-输出"></a>

## ELF executables and objects for experimental targets

After import expansion and call specialization, the
[experimental targets](../architecture/targets.md) `loongarch64-linux`,
`ppc64le-linux` and `mips64el-linux` use
[`scalar_program`](../../coffee/driver/src/scalar.cf). It calls `module_ast`
to check, lower and optimize the program, then verifies the SSA form of
each retained function. Both output modes share the stack frame layout
and argument handling. Each resolves branches within individual functions.

- **Static executable (`ET_EXEC`).** This is the default. The entry
  stub calls `def main() -> int` and uses the return value as the exit
  status. The driver patches all direct calls within the module, including
  recursive calls. External calls fail compilation.
- **Relocatable object (`ET_REL`).** With `--emit-obj`,
  [`scalar_object.cf`](../../coffee/driver/src/scalar_object.cf) emits a
  relocation for every remaining direct call, including calls within the
  same object. The driver emits `_start` only when the module defines
  `main`. A library can omit both. All function parameters and results
  must use `I64`. External calls require a fixed-arity declaration in a
  user-supplied `.cfc` file with 64-bit integer arguments and a 64-bit
  integer result. The driver writes the object and reads it back to check
  its contents before returning.

The [cross-object tests](../architecture/scalar-objects.md) use LLD to
link two Coffee objects statically and QEMU to run the executable. The
driver leaves linking and execution to the caller. These targets have
no integration with Coffee's linker, runtime, JIT or sandbox.

<a id="增量构建复用了什么"></a>

## What incremental builds reuse

When you build an executable with `--incremental DIR`, the driver checks
the records in `DIR`. A manifest hit skips the rest of the pipeline.
On a miss, the driver can still reuse individual results.

| Record | What the driver checks and reuses |
|---|---|
| `build.manifest` | Only a built-in static link with no external libraries qualifies. The compiler binary, working directory, full argument list, source files, objects, associated records and executable must match. Previously unreadable search candidates must still be unreadable. A hit skips expansion, parsing, object key computation and linking. |
| `.imports` | The driver looks up each source path and checks compiler and source digests. It reuses top-level import tokens, repeats the path search and binds names again. To rebuild the index, it lexes through the last possible import line. If that fails, it scans the whole file. |
| `tokens-N` | For each [complete segment of expanded source](../../coffee/driver/INCREMENTAL.md#分段记号), the driver checks the compiler, segment bytes and relative token positions. If lexical state might cross a boundary, it scans the entire expanded source. |
| `bindings` | After checking imports and declarations, the [module binder](../../coffee/driver/src/module_binding.cf) reuses declaration positions in unchanged segments and replays valid alias substitutions. |
| `suites` | The [incremental parser](../../coffee/driver/src/incr_parse.cf) retains the full primary token stream and function headers. In non-debug builds it can skip parsing long function bodies in unchanged files. |
| `ownership` | The [incremental front end](../../coffee/driver/src/incr_own.cf) checks declarations, bodies and transitive calls to recover the origins of borrows returned by unchanged functions. If it cannot establish that reuse is safe, it repeats the checks and rebuilds the full tree as needed. |
| `.o`, `.key`, `.rt` | `driver/src/incr.cf` checks each unit's object key, object contents and runtime flag. Only units that need recompiling reach the backend. Use `-j` to compile those units in parallel. |
| `build.relink` | If all objects are identical, the driver reuses the verified static executable. If only live code in one object changed, it tries to [reuse the previous layout](../../coffee/ld/src/relink.cf). If verification fails, it performs a full link. |

**Reading `--time`.** In a whole-program native build, `rename` includes
the initial parse and call specialization. The indented timings break
down `object`. Adding them to `object` would count that time twice.

| Timing | Work included |
|---|---|
| `sema` | Prepare formatting helpers, hoist local classes and check scopes. |
| `types`, `own` | Check types and solve ownership constraints, respectively. |
| `lower`, `optimize` | Lower the program to IR and optimize the module. |
| `codegen`, `encode` | Generate machine code and encode the object file. |

On Linux, `link` includes writing files to disk. For static builds it
also includes compiling the runtime. With `--emit-obj` the build stops
before linking.

In an incremental build, `cache hit` means the entire build was reused.
The `modules` and `bindings` lines count reused import indexes and
bindings. Look for skipped function bodies under `parser`, reused borrow
information under `ownership` and reused objects under `incremental`.
Separate messages report reuse of a static executable or its layout.
Dynamic linking, external libraries and extra output such as `--emit-ir`
bypass the manifest check. See
[incremental compilation](../../coffee/driver/INCREMENTAL.md) for details.

**Tea and the JIT.** [Tea](tea.md#local-dependencies-and-tea-deps) turns
local dependencies into an ordered list of `-I` arguments. On Linux,
[`tea build` and `tea run`](tea.md#tea-build-and-tea-run) invoke the driver
every time and pass `--incremental` by default. Use `--whole` for a
whole-program build. Separately, `tea jit` uses `.cflib.inputs` to check
the compiler command, working directory, compiler binary, candidate
source files and CFL2 contents. `cfjit --cache` reuses a machine code
image stored in a `.cim` file.

<a id="从哪里观察各阶段"></a>

## Inspect the pipeline

- **Expanded source.** Use `--emit-flat` to investigate imports and name
  conflicts. For example, after `from math_util import twice`, look for
  the renamed definition of `twice` and its call sites. A C import such
  as `from libc import write of c` remains visible in the expanded text.
  Later diagnostics point back to the original source where possible.
  To check multiple files through
  `parser`, `sema`, `types` or `own`, use
  [`corpus`](../../coffee/driver/tools/corpus.md).
- **Intermediate representation.** Use `--verify` to check the IR before
  native code generation. `tea test` enables this check when compiling
  test files. Use `--emit-ir` to print the [textual IR](ir.md).
- **JIT execution.** Use `--emit-lib=runtime` to write a [CFL2 module](ir-object.md).
  Add `-g` to write a `.map` file alongside it. `cfjit` generates and
  runs machine code without the native object link step. It runs `main`
  by default. With `cfjit --worker` you can name an entry point, pass
  zero to eight `i64` arguments, specify an `i64` or `void` result and
  set an optional timeout. On Linux, `cfjit --worker --sandbox` supports
  named calls, closes the guest's standard streams and rejects host
  imports. Use `--mem=N` to limit the heap.
- **Object files and Windows linking.** Use `--emit-obj` to stop at the
  object file. On Win64, both ordinary `main` functions and exported
  `c def` functions preserve nonvolatile registers. For supported imports,
  Coffee's built-in linker turns COFF into PE by default. When targeting
  Windows from Linux, `--dynamic` selects MinGW-w64. Windows targets
  reject `--static`.
- **Linux linking.** On targets with runtime support, the driver tries a
  static link automatically when the built-in runtime covers the required
  C functions and object files or archives are available for any external
  libraries. Use `--static` to require a successful static link. See
  [Link a C library](../how-to/link-a-c-library.md) for dynamic linking
  and cross-compilation requirements.

<a id="规则与目标"></a>

## Rules and targets

- [Type rules](../../coffee/types/RULES.md),
  [storage table](../../coffee/types/STORAGE.md) and
  [ownership and borrowing](../../coffee/own/RULES.md)
- [x86-64](x86-backend.md), [AArch64](aarch64-backend.md),
  [RISC-V 64](riscv64-backend.md) and [Windows](windows-backend.md)
- [Command-line options](cli.md),
  [build the compiler](../how-to/build-the-compiler.md) and
  [run the tests](../how-to/run-the-tests.md)

The original Rust/LLVM compiler required a tree of imports. The driver
and Tea listed shared modules explicitly in order. The self-hosting
driver now resolves module dependencies, and Coffee has retired the
textual LLVM backend. See the [bootstrapping notes](../explanation/stage0.md)
for the history.
