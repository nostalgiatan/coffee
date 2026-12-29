<a id="命令行参考coffee2"></a>

# `coffee2` command-line reference

[简体中文](cli.zh-CN.md)

Give `coffee2` one entry file and use `-I` to add module search paths.
For a local project, [Tea](tea.md) reads the include directories from
`coffee.toml`. Coffee does not fetch remote packages.

Run `coffee2 --help` to list the available switches or `coffee2 --version`
to check the toolchain version. Either command returns 0 when used alone.

### Locate the standard library

An installed compiler resolves `std` and `std.*` in order through explicit
include paths, `library/std/src` under the working directory and the
[SDK next to the tool](../../coffee/driver/src/sdk_path.cf). For a Linux
`PREFIX/bin/coffee2` the last location is `PREFIX/library/std/src`.
Windows and macOS also accept a flat kit with `library` beside the tool.
Keep the directory tree together when moving the kit. Only standard
imports use this extra location. The selected target still determines
which `std.platform` adapter to load. A loose development binary can use
`-I /path/to/library`. Changing SDK roots invalidates incremental reuse.

```text
coffee2 input.cf [-o output] [-I dir|path/name.cfc|name.cflib]... [-O0|-O1|-O2|-O3]
                 [--emit-obj|--emit-flat|--emit-lib=runtime|--emit-lib|--shared] [--emit-ir] [--have-c]
                 [--lines file] [--stats] [--lint-perf] [--incremental dir|--modules dir] [-j n]
                 [--function-units] [--dev-link] [--diagnostics=json] [--frozen-imports [--edit-module PATH]]
                 [--static|--dynamic|--no-cc] [-g] [--align] [--verify] [--time|--time=trace]
                 [--pic] [--target=TARGET] [--sandbox] [--strength=N]
coffee2 --link-modules dir -o output [--incremental cache [--dev-link]] [--target=TARGET]
coffee2 -c header.h [-o output.cfc]
```

This reference assumes a Linux host. The [Windows preview](../../coffee/platform/windows/README.md)
produces a Win64 executable by default. It also supports `--emit-obj`,
`--emit-lib=runtime`, `--emit-flat`, `-I dir`, `--verify` and `-j 1`. Windows and macOS support
`--incremental`, `--modules` and cached `--link-modules` for native applications.
C header conversion and parallel compilation require a Linux host.

<a id="选项"></a>

## Options

### Input and output

| Option | Effect |
|---|---|
| `input.cf` | Compile exactly one entry file and its imports. |
| `-o output` | Set the output path. See [default output names](#default-output-names). |
| `-I dir` | Search this directory for Coffee modules and `.cfc` files. Repeat to add more directories. |
| `-I path/name.cfc` | Bind the C declarations for `name` to `name.o` or `libname.a` in the same directory. The object takes precedence. Requires the built-in static linker on a standard Linux target. |
| `--emit-obj` | Write a native object file and stop before linking. |
| `--emit-flat` | Write one source file after expanding imports and rewriting the source. |
| `--emit-lib` | Build a [portable library](../architecture/cflib.md) from self-contained functions with scalar values, integer borrows, length views, read-only fixed arrays, `take str` or acyclic classes with `int`, `bool`, `u8`, `str` and nested class fields. `foo.cf` produces `foo.cflib`. |
| `-I name.cflib` | Import `c def` signatures and link selected functions. Use `--static` on Linux or `--no-cc` on Windows and macOS. Mac direct links allow [selected libSystem calls](../../coffee/ld/tests/mach-imports.md). With `--emit-obj`, the library supplies declarations and calls remain unresolved. Linux `--incremental` caches generated objects. |
| `--shared` | Use the full compiler with source or a portable `.cflib` from `--emit-lib`. Runtime modules are not valid inputs. The [Linux linker](../../coffee/ld/src/shared_elf.cf) accepts one Coffee PIC object on x86-64, AArch64 or RV64. Imports are limited to memory operations, `write`, `exit`, `strlen` and `strcmp`. Defaults to `<input>.so`. On x64 and ARM64 Windows, emit a [single-object DLL](../../coffee/ld/tests/pe-shared.md) with named function exports, defaulting to `<input>.dll`. On Intel and Apple silicon Macs, emit [a Mach-O library](../../coffee/ld/README.md#mach-o-links) with public exports and supported libSystem imports. The default is `<input>.dylib`. |
| `-c name.cflib` | Write `name.cfc` from the export index. Use `--emit-obj` separately on a portable library to materialize an object for the selected target. |
| `--check-lib FILE [--target=NAME] [--features=a,b] [--entry=NAME [--signature=SIGNATURE]]` | [Check a library](ir-object.md#check-a-library-before-transfer) for a target, feature set and lowered entry signature without linking or executing code. |
| `--inspect-lib FILE` | Decode a runtime library for the target recorded in its header. Accepts the same options as `--check-lib`. An explicit `--target` must match. |
| `--emit-lib=runtime` | Write a [CFL2 module](ir-object.md) for `cfjit`. Add `-g` to write a separate `.map` file. |
| `--emit-ir` | Print the intermediate representation (IR) so you can inspect the generated instructions. |
| `-c`, `--gen-cfc` | [Convert a C header to Coffee declarations](#import-a-c-header) and stop. |
| `--have-c` | [Export C declarations](#export-a-c-header) for functions defined in the entry file before compiling it. |

### Code generation and linking

| Option | Effect |
|---|---|
| `--target=TARGET` | Select a [code generation target](#code-generation-targets). By default, the Linux driver reads its own ELF header to identify x86-64, AArch64 or RV64. |
| `-O0` | Disable the IR optimizer. |
| `-O1` | Default. Enable IR optimization. The inliner considers callees with up to 12 IR instructions. |
| `-O2` | Raise the inlining limit to 24 instructions for calls inside loops. Keep the limit at 12 elsewhere. |
| `-O3` | Consider up to 40 instructions inside loops and 24 elsewhere. Allow up to eight successful vectorization passes per function, up from four. |
| `--strength=N` | Override loop optimizations for debugging. Use a single digit from 0 to 7. Add 1 for product strength reduction, 2 for address strength reduction and 4 for constant threading. Put this option after `--target`, which resets the mask. |
| `--align` | Align each function to a 16-byte boundary. Tea enables this for release builds. Omitting it lets the compiler pack functions more tightly. |
| `--dll-entry=NAME`, `--dll-def=FILE` | Windows `--shared` only. Select a private loader callback or choose public functions with explicit ordinals. See the [DLL example](../../coffee/ld/tests/pe-shared.md#select-a-loader-callback-and-public-abi). |
| `--dll-crt=NAME` | Windows `--shared` only. Select `msvcrt` (default), `ucrtbase` or `ucrt-heap` (only the allocator family uses UCRT) for the DLL’s direct CRT imports. See the [supported imports](../../coffee/ld/tests/pe-shared.md#choose-the-windows-c-runtime). |
| `--coff-order=source` | Prefix Windows COFF function section suffixes with the emission index. Requires a non-incremental `--emit-obj` or `--shared` build. See [COFF ordering](windows-backend.md#coff-objects). |
| `--pic` | Prepare an object for a shared library. On ELF, hide symbols other than `c def` exports so the linker can resolve references within the shared object. Off by default. |
| `--sandbox` | Generate sandboxed code. See [cfjit](../../coffee/jit/README.md) for how to run a sandboxed module. |
| `--verify` | Check each function's IR before generating machine code. Standard backends skip this check by default. `tea test` enables it. Experimental scalar backends always verify every retained function. |
| `--static` | Require a static executable. Standard Linux targets use the [built-in linker and runtime](#linking-on-linux) and support `--incremental`. Experimental scalar targets write a static executable directly and reject `--static` with `--emit-obj`. |
| `--dynamic` | Skip automatic static linking. The driver normally invokes `cc`. Linux executable units that call `syscall` supply a weak `cf_syscall` so multiple objects can link together. For a Windows target on Linux, it invokes MinGW-w64. |
| `--no-cc` | Use Coffee's dynamic linker on Linux x86-64, AArch64 or RV64. For Windows targets, require the built-in PE linker, which reports an error if it can't resolve an import. |

### Build and inspection options

| Option | Effect |
|---|---|
| `--diagnostics=json` | Print [source diagnostics](#source-diagnostics) as newline-delimited JSON. |
| `--dev-link` | Enable [development layouts](../architecture/compilation-sessions.md#development-linking). Use `--function-units` with `--modules DIR`, or `--link-modules DIR --incremental CACHE`. Static Linux x86-64 also supports `--incremental DIR --function-units`. Eligible ELF functions can move behind a jump. PE and Mach-O can move overflowing text to the tail. Omit this flag for compact output. |
| `--function-units` | Split eligible top-level definitions in the entry file into [independent build units](../architecture/modular-bootstrap.md#function-units). Use with `--incremental` or `--modules` on a source build without `-g`. Disables inlining of split definitions into callers. |
| `--frozen-imports` | Edit only the entry against a [checked local view](../architecture/modular-bootstrap.md#checked-imports) from a matching `--modules dir` build. Ignores changes to imported sources and search candidates. Fails on missing or incompatible records. Omit the switch to refresh from live sources. |
| `--edit-module PATH` | With `--frozen-imports`, read only a recorded imported file or the recorded imports beneath a directory. The entry and other files stay pinned. A change requiring another unit to rebuild is rejected unless it is also selected. |
| `--modules dir` | Build a closed Linux static, Windows PE or macOS Mach-O program and export its [checked units](../architecture/modular-bootstrap.md). Reuse native objects on edits. Use `-j 1` on Windows and macOS hosts. |
| `--link-modules dir -o output` | Read only `modules.manifest` and its runtime libraries. Match the build target and alignment. Add `--incremental cache` to reuse verified native units, restore a missing executable or replay compatible code and equal-length live literal edits on Linux ELF. See `--dev-link` for optional host layout reuse. |
| `--incremental dir` | Save the build manifest, import indexes, borrow summaries and per-file objects in a local [incremental cache](#incremental-cache). A manifest hit can reuse the entire executable. |
| `-j n` | Compile up to `n` files at a time in an incremental build. Worker processes share the front end's results. The default is the number of online processors, with a limit of 16 workers. Output is byte-for-byte identical to `-j 1`. |
| `-g` | Keep symbols and generate [debug information](#debug-information). |
| `--lines file` | Write a [source line table](#map-addresses-to-source-lines) for a non-incremental native build. |
| `--stats` | Print [code size and instruction counts](#compiler-reports) for the 30 largest functions and totals for the whole program. |
| `--lint-perf` | Report [potential performance problems and redundant operations](#compiler-reports). |
| `--time` | Report elapsed wall time in milliseconds for each build phase. |
| `--time=trace` | Write a CFTRACE record for each timed phase. Capture standard output with `coffee2 main.cf --time=trace -o app > build.trace` and inspect it with `cfprof --trace build.trace` on Linux. On Windows and macOS, build the [standalone reader](../../coffee/prof/README.md#analyze-compiler-phases-offline). Each record has five tab-separated fields in order, `CFTRACE`, version `1`, depth, elapsed nanoseconds and phase name. Ignore other lines. Children precede their parent. Sum depth 0 only because `object` includes its depth 1 children. Spaces in phase names become underscores. Incompatible with `--diagnostics=json`. |

### Source diagnostics

`coffee2 main.cf --diagnostics=json` writes one object per parse, scope,
type or ownership error to standard output. Missing modules, invalid import syntax, missing C declarations and name conflicts
use category `import`, code 600 and column 1 on the import line. An unterminated
delimiter points back to the opener. Other end-of-file errors retain the source
path and the final position, including after a trailing newline. `tea check --json`
forwards these records without an extra compiler exit message. A Linux session keeps its
one-byte replies on stdout and sends diagnostics to stderr. The process
status still signals failure. A missing input, a bad command line or a
linker failure can still produce plain text. Omit `--time`, `--stats`,
`--lint-perf` and `--emit-ir` when requesting JSON.

A function declared to return `int` that returns `"wrong"` yields this line.

```json
{"file":"type.cf","line":2,"column":12,"category":"type","code":100,"message":"type finding E100","help":"type mismatch. Check the value against the expected argument, variable or return type.","expected":"int","actual":"str","origin":null}
```

The code is numeric. Use the category to distinguish parser codes.
Locations refer to the original source using one-based lines and byte
columns. A position can be unavailable. `origin` is a position object
for a unique move or release and `null` otherwise. For E100, `expected`
and `actual` use source type names, with defining paths for conflicting
imports. Unknown strings are empty. Invalid UTF-8 in a filename is lossy.
JSON includes findings past the text display limit.

### Import a C header

`coffee2 -c header.h` writes `header.cfc` beside the input. Use `-o` to
choose another path. The driver reads the header as plain text. It skips
preprocessing, including macro expansion and `#include` files.

Each supported function declaration becomes one `c def` line. The driver
omits `static` functions and marks unsupported declarations with a
`# skipped` comment. Examples include functions that pass a structure by
value or use `long double`.

| C declaration | Coffee equivalent |
|---|---|
| `char`, `short`, `int` | `int(1)+`, `int(2)+`, `int(4)+`, respectively. Unsigned versions use the `-` suffix. |
| `long`, `long long`, `size_t`, `ssize_t` | `int` |
| `unsigned long`, `unsigned long long` | `int(8)-` |
| `float`, `double` | `float(4)`, `float`, respectively |
| `_Bool` | `bool` |
| `char *` or `const char *` | `str` for a parameter (including `char[]`) and `object` for a return value, as in [libc.cfc](../../library/cfc/libc.cfc) |
| `struct` or `union`, including a `typedef` name | `type Name: object`. A pointer to the type becomes `Name`. |
| `void *`, other pointers and function pointers | `object`. Array parameters follow the corresponding pointer rules. |
| `...` | `args: object` |
| `enum` | `int(4)+` |

### Export a C header

`coffee2 input.cf --have-c` writes `input.h` before compilation. Only
`c def` functions with bodies in `input.cf` qualify. The driver skips
classes and imported modules. If it finds no qualifying functions, it
prints a warning and continues without writing a header.

| Coffee type | C type |
|---|---|
| `int` | `long long` |
| `int(4)+` | `int` |
| `int(N)-` | The unsigned integer type of the same width |
| `float` | `double` |
| `str` | `const char*` |
| `object` | `void*` |
| `X` declared with `type X: object` | `X*`. The header also declares `typedef struct X X;` |

### Map addresses to source lines

Build with `-g --lines file` to keep the symbol table and write a line
table. Each `F function` record starts a function. Its `L offset file:line`
records give the byte offset from the start of the function where each
source line's machine code begins. The driver skips instructions it can't
map to a source file, including generated runtime code.

From the repository root, run
`coffee/driver/tools/cfline.sh exe file address` with a hexadecimal code
address such as `0x401008`. The script prints `function+offset file:line`
or `?` for an unknown source location.

### Compiler reports

For a native build without `--incremental`, both `--stats` and
`--lint-perf` write to standard output after code generation.

- `--stats` ranks functions by machine code size in bytes. Each row counts
  IR instructions, basic blocks, loops, loads, stores, calls, allocations,
  traps (bounds and division-by-zero checks), values in the stack frame
  (`spills`) and saved registers. The last numeric column gives the frame
  size in bytes. Totals cover all program functions and exclude the
  runtime linked in later.
- `--lint-perf` prints findings in the form
  `file:line: perf: in 'function': message` or
  `file:line: pointless: in 'function': message`. It flags allocations,
  `memcpy` calls that copy strings or aggregates, and division by a
  loop-invariant value inside loops. It also detects consecutive loads
  from the same address, variables written but never read, allocations
  freed without use, adding zero, multiplying by one and comparing a value
  with itself. More than 16 values in the stack frame can signal register
  pressure. See [Find hot spots and redundant code](../how-to/find-hot-spots.md).

In a whole-program native build, the seven indented rows in `--time`
break down the `object` phase. Sum only the outer rows for the total.
Incremental builds report how many files the compiler reused. With one
worker, the driver sums the per-file times by phase. With multiple
workers, `units` gives the elapsed time for their combined work.

### Debug information

For Linux executables, `-g` keeps the section headers and a symbol table
with names, sizes and addresses for functions and data. GDB and `perf`
can then show symbol names. Without `-g`, the built-in static linker
omits both tables and the driver passes `-s` when linking with `cc`.

DWARF 4 records each function as a subprogram with a line number sequence
and call frame information in `.debug_frame`. GDB can set breakpoints by
source line, step through the source and show `file:line` in a backtrace
(`bt`), even at the first instruction of a function. Valgrind and
Callgrind can also report source locations. Paths refer to the original
`.cf` files. Relative paths use the build's working directory.

| Build | How the driver generates debug information |
|---|---|
| `--static` | The built-in linker generates DWARF, including variables for whole-program builds. |
| `--dynamic` with `cc` | The driver uses the executable's symbol table to add DWARF after linking, including variables for whole-program builds. |
| `--incremental` | Each object carries a line table. The linked program supports line numbers and backtraces. Variable information is unavailable because type IDs are local to each file. |
| JIT | Use `cfjit --gdb`. |

In a whole-program debug build, parameters and local variables occupy
stack slots at every optimization level. This can slow down the program.
In GDB, use `info args`, `info locals`, `print x`, `print *p` and `ptype`
to inspect them.

- A class variable appears as a pointer to a structure. A reference to
  the class (`&Class`) uses the same pointer.
- A `str` appears as a string. Buffers (`buf`), slices and tuples appear
  as structures.
- An enum with a payload shows a `tag` and the fields of each variant.
  Only the fields of the variant selected by `tag` are valid.

<a id="代码生成目标"></a>

## Code generation targets

| `--target=` value | Output and usage |
|---|---|
| `x86_64-linux`, `aarch64-linux`, `riscv64-linux` | The `-linux` suffix is optional. Use `--emit-obj` for ELF objects and `--static` for static executables. See the cross-compilation guides for [AArch64](aarch64-backend.md) and [RV64](riscv64-backend.md). |
| `riscv64-linux-rva22`, `riscv64-linux-rva23` | RVA22 enables Zba and Zbb. RVA23 also enables the vector extension. |
| `x86_64-windows`, `x86_64-windows-gnu` | The [Windows target](windows-backend.md) uses the Win64 calling convention. The built-in PE linker also accepts multiple same-target Coffee COFF inputs with `--link-objects a.obj b.obj --no-cc`. For Windows x64 and ARM64 objects, add `--import-lib=kernel32` or another supported library after `--link-objects`. Each name can appear once. The linker checks each symbol against the selected libraries. On Linux, use `--dynamic` to cross-link with MinGW-w64. |
| `x86_64-linux-ms` | Test the Win64 calling convention in an ELF object. |
| `loongarch64-linux`, `ppc64le-linux`, `mips64el-linux` | These [experimental scalar targets](../architecture/targets.md) require the full name. They produce static ELF64 executables by default. Use `--emit-obj` for [restricted ELF64 objects](../architecture/scalar-objects.md). |

[Portable targets](portable-targets.md) add `wasm32-none` for standalone
WebAssembly and nine native object targets. Use `--emit-obj` with
`x86_64-macos`, `aarch64-macos`, `aarch64-windows` or any of `x86_64`,
`aarch64`, `riscv64` followed by `-freebsd` or `-none`.
Use `--target=aarch64-windows --no-cc` to produce an EXE directly.
Use `--target=aarch64-macos --no-cc` to link self-contained functions
with literals and writable globals directly, including `--link-objects` input. See [Mac limits](portable-targets.md#choose-the-linker).
For a partial Mach-O link, use `--target=aarch64-macos --link-objects a.o b.o --emit-obj -o combined.o` or select Intel macOS.

<a id="实验标量目标"></a>

### Compile-time configuration

Use `--features=fast,trace`, `--test` and `-g` for
[conditional suites](../../SYNTAX.md#compile-time-selection). The driver
uses the output target for imports and keeps the host separate. For a
compiler limited to one target see [profiles](profiles.md).

### Experimental scalar targets

By default, the driver writes a static executable (`ET_EXEC`) directly.
`--static` is optional. Define a `main` function with no arguments. You can
use loops, direct calls within the module and recursion. Calls across
object files require separate compilation.

Use `--emit-ir` to inspect the static single assignment (SSA) form or
`--emit-flat` to stop after expanding the source. For a program within the
[instruction and stack slot limits](../architecture/targets.md#从-ssa-生成-elf),
compile and run it under QEMU as follows.

```bash
coffee2 input.cf --target=loongarch64-linux -O1 --emit-ir -j 1 -o app
qemu-loongarch64 ./app
```

To compile the [example client and library](../architecture/scalar-objects.md#如何分开编译)
separately, use `--emit-obj`. The driver stops after writing a little-endian
ELF64 relocatable object (`ET_REL`). Without `-o`, it keeps the input
extension in the output name, as in `client.cf.o`.

```bash
coffee2 client.cf --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o client.o
coffee2 calc.cf   --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o calc.o
```

- The client uses `from calc import twice of c` to read the `c def`
  declaration in your `calc.cfc`. Each external function must take a fixed
  number of 64-bit integers and return a 64-bit integer. An ordinary
  Coffee import expands the implementation into the same module.
- Each object must define at least one function. All parameters and
  results must have IR type `I64`. Global data, built-in library calls,
  `cf_syscall` and variadic functions are unsupported.
- A library may omit `main`. An object with a zero-argument `main` also
  defines the reserved symbol `_start`. Link exactly one such object.
- On Linux, run `coffee2 --target=loongarch64-linux --link-objects client.o calc.o -o app`.
  The built-in linker accepts the restricted Coffee layout. The tests also
  use LLD for comparison. The linker resolves symbols by name alone, so make sure
  each declaration matches its definition in the other object.

All three targets reject `--emit-lib=runtime`, `--incremental`, `--dynamic`,
`--no-cc`, `--pic`, `--sandbox`, `-g`, `--lines`, `--stats`, `--lint-perf`,
`-c` (`--gen-cfc`), `--have-c` and explicit static bindings such as
`-I path/name.cfc`. You can use `-I dir` to find declarations.
`--emit-obj` also rejects `--static`, `--emit-flat`, `--align` and any
nonzero `--strength` mask still in effect.

### Run a runtime library on Linux

Use `cfjit --print-target` to identify the running JIT. A guest JIT
reports its own architecture under QEMU. With an AArch64 build in the
current directory, the first command below prints `aarch64-linux`.

```bash
qemu-aarch64 ./cfjit.aarch64 --print-target
coffee2 app.cf --target=aarch64-linux --emit-lib=runtime -o app.cflib
qemu-aarch64 ./cfjit.aarch64 app.cflib --sandbox
```

`coffee2 --target=TARGET` chooses the output. An optional `--target=TARGET`
after the module name checks the running JIT and exits with status 2 on
a mismatch. Rebuild a runtime library if its OS, CPU, ABI or ISA profile
differs. [Tea](tea.md#tea-jit) can infer the build target with `--runner`.
Use `cfjit --help` for program and worker options.

<a id="增量缓存"></a>

## Incremental cache

For eligible builds, `--incremental dir` checks `dir/build.manifest`
before expanding dependencies. This covers explicit and automatic static
links on Linux and closed native applications on Windows and macOS.

On Windows and macOS, run `coffee2 main.cf --incremental cache --verify --time`
twice. The target OS and CPU must match the compiler host. The driver uses
one process and the same checked libraries, `modules.manifest` and built-in
PE or Mach-O linker as `--modules`. It never falls back to `cc`. Omit `-j`
or use `-j 1`. You can add `--no-cc` or `--function-units --dev-link`.
Object, library, flat and debug outputs, external library inputs, `--static`
and external `--dynamic` links are unsupported. Use explicit `--modules` for
`--frozen-imports`. Switching between the two spellings changes the cache key.

To reproduce a cache hit, run the same command in the same directory.
Keep all arguments in the same order, including `-j`, `-o` and `--time`.
The driver checks the compiler binary, working directory, command line,
all source files, cached objects and records, and the executable. Every
path that failed an earlier lookup must still be unreadable. If all
checks pass, the driver skips expansion, parsing, object key computation
and linking. With `--time`, you'll see `cache hit`.

On a miss, the driver can still reuse earlier work.

1. It searches for modules again and reuses `.imports` indexes and
   `bindings` records for declaration locations and renames. In builds
   without `-g`, the `suites` cache can also skip parsing long, unchanged
   function bodies.
2. [Local type records](../architecture/compilation-sessions.md#type-records)
   can restore declarations, methods and implicit borrow rewrites. With
   `--time`, `local AST` counts ranges that needed checking on a private
   tree. `body symbols` sums the private symbol rows across those ranges,
   counting a shared dependency once per importer. `typed bodies` reports how many ranges replayed or were recorded.
3. If declarations are stable, the `ownership` cache can restore the
   sources of borrows returned by unchanged functions. When a changed
   body may carry references, the driver follows the call graph to
   recheck affected functions. Missing or corrupt summaries trigger a
   full check. With `--time`, the driver counts functions checked, reused
   and analyzed to infer borrow sources. On Linux, `-j N` also limits
   parallel [ownership workers](../../coffee/driver/tools/check-loan-workers.sh).
   The `loan units` line reports the number of ranges with functions
   to check, how many rounds ran (including reporting), and the
   peak number of workers including the parent. A session runs serially.
4. Object keys determine which files need new machine code. The built-in
   static linker can reuse the executable if the object bytes match.
   If one or more objects change and all layout checks pass, the linker
   can update the affected regions together.

See [Incremental compilation and module import caching](../../coffee/driver/INCREMENTAL.md)
for restrictions on dynamic linking, external libraries and extra outputs.

<a id="默认输出"></a>

## Default output names

| Mode | Output without `-o` |
|---|---|
| Executable | `a.exe` for Windows targets, `a.out` otherwise |
| `--emit-obj` | `<input>.o` |
| `--emit-flat` | `<input>.flat` |
| `--emit-lib` | `input.cflib` |
| `--emit-lib=runtime` | `input.runtime.<target>.cflib`, including `-ms`, `-rva22` or `-rva23` when selected |
| `-c`, `--gen-cfc` | `header.h` becomes `header.cfc` |

Object and flat output append a suffix to the full input path. For example, `--emit-obj` turns `input.cf` into `input.cf.o`.

<a id="模块与-c-库"></a>

## Modules and C libraries

For a Coffee import, the driver searches the importing file's directory
first, then the `-I` directories in command-line order. It inserts each
module once, before the file that imports it. It removes
`from … import …` and `import … as …` lines and keeps C imports such as
`from … import … of c`.

The compiler includes signatures for libc and libm. For other C libraries,
it looks for `<name>.cfc` in the source directory, then the `-I`
directories, then the `lib/` subdirectories of those locations. When
linking with `cc`, the driver adds the directory containing the declaration
file to the library search path (`-L`) and runtime search path (rpath).
It requests the library with `-l<name>`.

An explicit `-I path/name.cfc` binding takes precedence over directory
searches. The driver links all explicitly bound static inputs in the
order given. List each library before the libraries it depends on.
[Tea](../../coffee/tea/NATIVE_DEPS.md) can generate these arguments from
the native dependency graph.

### Linking on Linux

On x86-64, AArch64 and RV64 Linux, the driver tries the built-in static
linker when the bundled runtime and any `<name>.o` or `lib<name>.a` files
alongside the `.cfc` files cover the imports. Otherwise, it normally
invokes `cc`.

The [bundled C library](../../coffee/rt/src/min.cf) is written in Coffee.
It provides `malloc`, `calloc`, `free`, `memcpy`, `strlen`, `strdup`,
`strcmp`, `open`, `read`, `write`, `close`, `remove`, `access`, `getcwd`,
`chmod`, `fork`, `waitpid`, `system`, `clock_gettime` and `exit`, among
others. A forced static link also supports a limited `printf` for integer,
character and string arguments. With `--static`, a missing definition
such as `sqrt` from libm produces an `undefined symbol` error.

Switching targets resets default function alignment to one byte for x86-64
or four for AArch64 and RV64. An explicit `--align` keeps 16-byte alignment
with either order of the flags.

On Linux x86-64, AArch64 and RV64, `--no-cc` selects the built-in dynamic linker from
`cfld`. The driver also uses it when a dynamic link is needed and `cc`
is unavailable. It supports glibc and shared libraries (`.so`) through
`PT_INTERP`, `DT_NEEDED`, import stubs, the global offset table (GOT),
`BIND_NOW` and copy relocations. For [cross builds](../../coffee/driver/tests/dynamic_elf/README.md),
pass a target glibc directory with `-I`. This extra search path alone does
not add a runtime path. The guest still needs its glibc loader.

[Experimental scalar targets](#experimental-scalar-targets) bypass
automatic linking and write executables or relocatable objects directly.

<a id="退出码"></a>

## Exit codes

| Code | Meaning |
|---|---|
| 0 | Success |
| 1 | Compilation failed, a function couldn't be translated, or the driver couldn't read, write or link a file. |
| 2 | Invalid command-line usage |

<a id="限制"></a>

## Limitations

- The Linux driver reads arguments from `/proc/self/cmdline`. The Windows
  driver converts the wide-character command line to UTF-8 and rejects
  ASCII control characters.
- Host support and code generation support differ. See
  [platform support](../explanation/status.md) for the combinations you
  can build and run.
- Front-end diagnostics use the original file and line whenever possible,
  as in `lib/part.cf:2: scope error E200`. When the driver can locate the
  error, it shows the source, a marker and a one-based byte column.
  Common errors include a suggested fix. If the driver can't recover the
  original column, it labels the column in the expanded source. See
  [diagnostic examples](../../coffee/driver/DIAGNOSTICS.md).

<a id="相关"></a>

## Related guides

- [Build the compiler](../how-to/build-the-compiler.md)
- [Link a C library](../how-to/link-a-c-library.md)
- [Generate machine code](../how-to/emit-machine-code.md)
