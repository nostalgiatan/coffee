# Working on Coffee

Coffee uses indentation for blocks and checks types at compile time. Work on the
self-hosted compiler in [coffee/](coffee/). The [original Rust/LLVM compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38) is archived. Use [SYNTAX.md](SYNTAX.md) for current syntax
and the [pipeline](docs/reference/pipeline.md) for the compiler stages.

Before changing how the compiler passes data between stages, read the [data flow and roadmap](docs/architecture/README.md).
Keep [integration status and decisions](docs/architecture/roadmap.md) in sync with
changes to shared representations, dependencies and invalidation. Distinguish
isolated experiments from integrated results in the [validation record](docs/architecture/validation.md).

## Local workflow

Start at the repository root on Linux. Keep work files on the project disk.
Use the existing tools when current. To bootstrap on x86-64 or AArch64, run
the following in Bash.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

The [bootstrap](coffee/driver/README.md#bootstrap-on-linux) produces `coffee2`,
`tea`, `cflsp`, `cfjit` and `cfprof` without a host C compiler. The committed seed must
be able to compile the sources. Introduce a language feature before relying on
it in the compiler itself. If `gen1` and `gen2` differ, the script requires
`gen2` and `gen3` to match. Use `--refresh` only for an intentional seed update.
An x86-64 host can refresh both seeds. An AArch64 host refreshes its own.

### Additional tools

Build only the helper needed, using the same environment. These are separate
from the bootstrap. The commands below place all three next to `coffee2`.

```bash
includes=(-I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/lexer/src)
"$W/coffee2" coffee/driver/tools/corpus.cf "${includes[@]}" \
    -I coffee/own/src -I coffee/types/src -I coffee/sema/src -I coffee/parser/src \
    -j 1 --verify -o "$W/corpus"
"$W/coffee2" coffee/sema/tools/gen_c_names.cf "${includes[@]}" \
    -j 1 --verify -o "$W/gen_c_names"
"$W/coffee2" coffee/ir/tools/cross_cases.cf "${includes[@]}" -I coffee/driver/tools \
    -j 1 --verify --no-cc -o "$W/cross_cases"
```

- [corpus](coffee/driver/tools/corpus.md) checks entries and their imports
  through the selected front-end stage. Supply the program's `-I` directories.
- Run `"$W/gen_c_names" --check` from the repository root to compare
  [libc](library/cfc/libc.cfc) and [libm](library/cfc/libm.cfc) declarations
  with `coffee/sema/src/c_names.cf`. Regenerate with
  `"$W/gen_c_names" -o coffee/sema/src/c_names.cf` after changing those declarations.
- Run [cross_cases](coffee/ir/tools/cross_cases.md) from `coffee/` so it can
  find `compat/tests/`. [Cross CI](coffee/driver/tools/cross-gates.sh) builds its
  own runner in `$W/cross/` by default. It uses QEMU user mode and `ld.lld`
  to check the experimental [ELF objects](docs/architecture/scalar-objects.md). The Python
  AArch64 simulator is optional.

### Tests

Run [tea](coffee/tea/README.md) from the affected package. Start with the
relevant test file. Omit the filename to select the package's `tests/*.cf`.

```bash
(cd coffee/parser && tea test --compiler "$W/coffee2" -j 1 tests/test_smoke.cf)
```

Tea uses the in-tree standard library. When compiling Tea directly, include
`-I library` from the repository root. Run `tea fmt --check FILE.cf` on
changed sources and `tea check` in a package with a build entry. For a project
with a committed `coffee.lock`, use `--locked` to check declared inputs
before compiling. See the [Tea reference](docs/reference/tea.md).

`tea test` enables `--verify`. Check the selected count and read
`target/test/<stem>/compile.log` and `run.log` under the package for full output.
Some [IR](coffee/ir/README.md) and [compatibility](coffee/compat/README.md)
tests use Clang and AddressSanitizer. See [CI](.github/workflows/ci.yml) for
the stage list, standard library tests, differential checks and seed checks.

## Platform checks and stress tests

[CI](.github/workflows/ci.yml) runs on master and pull requests. The Linux
x86-64 and AArch64 runners [check both README examples and E302](coffee/driver/tools/readme-example.sh), exercise the native bootstrap and JIT, then send
16 waves of 32 requests to a private loopback server. Windows builds the
same [Coffee client](apps/cfserver/tools/stress.cf) with the SDK under test.
Each wave keeps all requests open and checks the complete responses in
reverse order. Tests fail on wrong bytes, timeouts and unexpected exits.
Timings are diagnostic because runner load varies.

Use **Run workflow** on the [CI page](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)
for 128 waves per platform, ten times the Linux x86-64 embedding cycles and
a separate compiler timing run. To reproduce the extended checks on Linux
x86-64, start from the bootstrap environment above.

```bash
apps/cfserver/tools/stress.sh "$W" 128
coffee/jit/tools/bench-native.sh "$W"
coffee/jit/tools/bench-embed.sh "$W" 100
coffee/driver/tools/measure-bootstrap.sh
```

For the 0.13 development build, see [managed JIT lifecycle and migration](docs/reference/managed-runtime.md).
For reproducible Linux, Windows and macOS A/B runs, follow the
[runtime comparison guide](coffee/jit/tools/perf/README.md).
Two independent jobs per performance target compare the same kernels,
first FFI calls, module profiles and resource use. The [runtime v2
measurements](docs/reference/managed-runtime.md#public-baseline-for-013-development)
also cover sparse and exhaustive use through 100,000 functions,
version-pinned calls, explicit warmup and RX page usage. See the
[earlier cross-platform results](docs/reference/runtime-series.md)
and the [earlier Linux baseline](docs/reference/runtime-linux.md).

The [Windows tests](coffee/platform/windows/tests/native.ps1) also exercise
both embedding examples, offline packaging, directory junctions, a locked
build and nonblocking sockets. Run them from a checkout with an unused
extracted SDK in PowerShell. The tests write new projects under the SDK.

```powershell
./coffee/platform/windows/tests/native.ps1 -Kit ./coffee-v0.12.2-windows-x86_64 -Waves 128
```

## Compiler map

- [driver](coffee/driver/README.md) expands and binds modules before parsing.
  `flat.cf`, `module_import.cf`, `module_scope.cf` and `alias.cf` handle the
  [import rules](coffee/driver/MODULES.md). `--emit-flat` shows the combined
  text. [Diagnostics](coffee/driver/DIAGNOSTICS.md) map lines back to the
  original file when possible.
- `lexer → parser → sema → types → own` produces tokens, an AST, resolved
  names, types and ownership checks. [IR](coffee/ir/README.md) lowers to SSA,
  optimizes functions and modules, and can serialize a [`.cflib` object](docs/reference/ir-object.md)
  before machine-code generation.
- x86-64, AArch64 and RV64 backends emit ELF on Linux. The [linker](coffee/ld/README.md)
  handles static links when the bundled runtime and supplied objects suffice.
  Dynamic links normally use `cc`. x86-64 Linux also supports built-in dynamic
  linking. The [Windows target](docs/reference/windows-backend.md) uses x86-64
  COFF and MinGW-w64.
- [Incremental builds](coffee/driver/src/incr.cf) cache one object per source
  file. Tokens, referenced interfaces, small bodies available for inlining,
  compiler changes, C declarations and optimization settings affect reuse.
  The front end checks bodies of stale files. Section collection removes
  unreachable functions at link time and compacts reachable data in objects
  marked with `.cf_gc1`.
- [cfjit](coffee/jit/README.md) loads IR and generates native code.
  `cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cflib ENTRY i64|void RESULT [ARG ...]`
  invokes a named export with 0–8 signed decimal i64 arguments. Use a fresh
  result path in a private directory. Put options before the module. A named sandbox
  entry cannot use host callbacks or standard streams. On expiry the worker kills and reaps the direct child and exits
  124. Without it the wait is blocking. The synchronous `*_isolated` calls have no
  deadline. Multithreaded hosts choose `CFJIT_WORKER` or `CFJIT_SANDBOX`
  in `cfjit_run` with the matching executable. Its timeouts and
  those of `cfjit_wait` return -7. Use `cfjit_map_i64` only for trusted,
  pure integer exports. See [host tests](coffee/jit/ISOLATION.md).
  [Rust and Python bindings](coffee/jit/bindings/README.md) are separate
  from bootstrap. After the JIT embed test, `coffee/jit/tools/test-bindings.sh`
  checks them against its exact CLI, libraries and modules.
  [cfprof](docs/reference/cfprof.md) samples native and JIT programs.

## Source conventions

- Write `from module import name`, `from module import f as g` or
  `import module as m` for Coffee and `from libc import write of c` for C.
  Libraries beyond libc and libm need a `<lib>.cfc` in a [driver search directory](coffee/driver/README.md#compile-a-program).
  `c def` exports a function under its C name.
- Use `#` (including `#word`) or `/* ... */` for comments. `//` is integer
  division. Use `def` for functions and function types, `->` for results
  and match arms, and `T.make()` for static calls. `copy` and `clean` are
  identifiers. Boolean literals are `True` and `False`. Comparisons bind
  tighter than `not`, then `and`, then `or`.
- Put `@catch(handler)` immediately before a function to handle local `raise`.
  For recoverable errors, put `raises Error` or a subtype after an explicit
  result type. Use `?` on a call to propagate and `try`/`except` to handle it.
- Resource parameters borrow read-only by default. Use `mut x: T` or `mut self`
  for updates and `take x: T` for ownership transfer. Explicit references use
  `&x` and `&T` for shared access, `&mut x` and `&mut T` for mutable access.
  Shared references forbid field and element writes. Use `take x` to move,
  `clone x` for an independent copy where supported, and `del x` for early drop.
- `int(N)+` and `int(N)-` are signed and unsigned N-byte integers. `int(4)+`
  corresponds to C `int`. `int` and `float` default to eight bytes. A `str`
  stores its byte length before the data and can contain NUL. `p as str` copies
  a C string. `buf<T>` owns its storage and resource elements, `[T]` is a view,
  and `object` is an unmanaged C handle.

## Bundled runtime

Keep bootstrap code within the bundled runtime. Use `say` in
[say.cf](coffee/lexer/src/say.cf) and the [file helpers](coffee/ir/src/files.cf)
for output and file access. Avoid dependencies on host stdio such as `printf`
or `fopen`. When adding runtime functions, check `keep_off_runtime` in
[lower.cf](coffee/ir/src/lower.cf) for symbol collisions. After editing
`coffee/rt/src/fmt.cf`, `min.cf` or `os_*.cf`, run `sh coffee/rt/gen.sh` to
regenerate `coffee/ir/src/fmtrt.cf` and `minrt.cf`. `min_rt_text` in
[target.cf](coffee/ir/src/target.cf) combines common and target-specific code.
