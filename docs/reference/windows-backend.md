<a id="windows-目标参考"></a>

# Windows target reference

[简体中文](windows-backend.zh-CN.md)

## Building a DLL

Use the full compiler to run `coffee2 api.cf --shared --target=x86_64-windows -o api.dll`.
The DLL exports named `c def` functions. For ARM64, substitute `aarch64-windows`.
The [built-in linker](../../coffee/ld/tests/pe-shared.md) also accepts a portable
`.cflib` as input to the same command. It links one object and produces no import library.
By default the DLL has no loader callback. Use `--dll-entry=NAME` to
set one and `--dll-def=FILE` to select names with stable ordinals. The
[Coffee client](../../coffee/ld/tests/pe/client.cf) resolves names at runtime.

For x86-64 source builds with `--dll-def`, add `--time` to see how many
functions skipped code generation. The driver keeps callbacks and
ownership helpers reachable from exports or the loader entry.

`--target=x86_64-windows` (alias `x86_64-windows-gnu`) reuses x86-64
instruction selection with the Win64 calling convention and COFF objects.
By default the [Coffee PE linker](../../coffee/ld/src/pe.cf) turns a single
whole-program Coffee object into a PE32+ console executable. For `prog.cf`
the default object name is `prog.cf.o`. The default executable is `a.exe`.

```bash
coffee2 prog.cf --target=x86_64-windows --emit-obj -o prog.obj
coffee2 prog.cf --target=x86_64-windows --no-cc -o prog.exe
```

Use `--no-cc` to require the built-in linker. When cross-compiling on Linux,
`--dynamic` selects MinGW-w64. Other external libraries require an external
linker. The Windows target rejects `--static`.

The built-in linker follows references from `main` and resolves imports only
for reachable code. It writes the import table, import address table and base
relocations for supported MSVCRT, Kernel32, Shell32, [Winsock 2](../../library/std/src/platform/windows/ws2_32.cfc)
and `cfjit.dll` functions. The EXE entry sets all three standard streams to
binary mode, preserving LF and Ctrl-Z bytes. The linker does not accept
arbitrary COFF objects, static archives or third-party DLLs. It emits no
structured exception handling (SEH) unwind data.

<a id="windows-宿主预览"></a>

## Link separate Coffee objects

```bash
coffee2 --target=x86_64-windows --link-objects score.obj entry.obj host.obj --no-cc -o demo.exe
```

The [COFF reader](../../coffee/ld/src/pe_objects.cf) accepts Coffee-generated
objects for one architecture with one `main`. Switch all inputs and the link
to `aarch64-windows` for ARM64. Names are resolved before reachability.
Keep signatures identical across files. Raw objects lack Coffee's library
list. The CRT is available by default. After `--link-objects`, add
`--import-lib=kernel32`, `--import-lib=shell32`, `--import-lib=ws2_32` or
`--import-lib=cfjit` as needed. Each library may appear once. Only
[listed symbols](../../coffee/ld/src/pe.cf) resolve. Archives, weak
symbols, COMDAT and arbitrary DLL imports remain unsupported.

The [Windows compiler bootstrap](../../coffee/platform/windows/builtin/build.ps1)
uses this path on x64 and ARM64. It links two objects with kernel32 and
shell32, then verifies the native compiler can reproduce its own image.
See the [build instructions](../../coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler).

## Windows host preview

The [SDK guide](../../coffee/platform/windows/README.md) includes PowerShell
examples, the runner's import list and both C and Coffee hosts. To assemble
the SDK on Linux, start at the repository root with current `coffee2` and
`tea` binaries and the MinGW-w64 cross tools. Use a fresh output directory.
Only the checks after the build require Wine. Use its default Z: drive mapping
and a dedicated prefix on disk.

```bash
export PATH="$PWD/target/coffee-seed:$PATH"
export WINEPREFIX="$PWD/target/win64-wine" WINEDEBUG=-all
coffee/platform/windows/build.sh target/win64
(cd target/win64 && wine cmd /c smoke.cmd)
coffee/platform/windows/tests/check.sh target/win64 target/win64-tests
coffee/tea/windows/tests/check.sh target/win64 target/win64-tests
coffee/tea/windows/tests/check-pack.sh target/win64 target/win64-tests
coffee/platform/windows/tests/portable.sh target/win64 target/win64-tests
apps/cfserver/tools/concurrent.sh target/win64-tests wine target/win64/cfserver.exe
```

- **Compiler.** `coffee2.exe` uses Windows argument and file adapters and
  defaults to a Win64 EXE. Select `--emit-obj`, `--emit-flat` or `--emit-lib=runtime`
  for other outputs. The SDK examples below use explicit output names
  (`-o hello.cflib` and `-o plugin.cflib`). Runtime output otherwise includes
  the target in its name. Use [`--incremental DIR`](cli.md#incremental-cache)
  for closed native executables or `--link-modules DIR --incremental CACHE`
  to reuse modules without source. Both modes run in a single process.
- **Projects and editors.** [Tea](tea.md) supports `init`, `deps`, `fmt`,
  `lock`, `update`, `recover`, `pack`, `unpack`, `check`, `build`, `run`, `test` and `lsp`.
  [cflsp](../../coffee/lsp/README.md) accepts local dependency paths from
  Tea or explicit `-I` directories. `tea.exe lsp --locked` checks dependencies
  before starting diagnostics, go to definition and completion.
- **Networking.** The PE linker imports `ws2_32.dll` on demand for `std.net`.
  This leaves the CFL2 runner's host function list unchanged.
- **Standalone execution.** `cfjit.exe hello.cflib` calls zero-argument `main`
  in process. It loads MSVCRT from the system directory, registers allowed
  functions and rejects unknown imports. Linux and Windows use different
  [CFL2 flags](ir-object.md).
- **Worker.** `cfjit.exe --worker --timeout-ms=5000 plugin.cflib price i64 price.txt 3 250`
  runs one call in a child and creates the result file on success. The caller
  can distinguish exit, crash and timeout. Run trusted modules only. File and
  network access remain unrestricted.
- **Embedding.** `cfjit.dll` resolves only external symbols registered by the
  host. Use the [C API](../../coffee/jit/include/cfjit.h) or the generated
  `cfjit.cfc` in the SDK. An in-process fault can terminate the host. On x86-64,
  query `cfjit_caps()` for worker, snapshot, asynchronous job and sandbox
  support. Use `cfjit_run` with a matching worker for an isolated call.
- **Validation.** The [validation record](../architecture/validation.md)
  covers earlier Wine runs from source to execution, both hosts, Chinese
  paths and a comparison of self-compiled COFF objects. The v0.10.0
  [release run](https://github.com/nostalgiatan/coffee/actions/runs/49186196182) also ran
  the extracted SDK's `smoke.cmd` on native Windows.

<a id="非阻塞-tcp-与本地-http-服务"></a>

### Nonblocking TCP and local HTTP

[cfserver](../../apps/cfserver/README.md) binds only to `127.0.0.1`, on port
8080 by default. Use `--port 0` for a system-assigned port or `--once` for
one request. The default `std.reactor` event loop handles
up to **32 concurrent connections**. It stops polling the listener while all slots are busy.
Each connection handles up to 100 requests in order. Receiving a request and sending
a response each have a five-second deadline. `GET /health` returns `ok`
and `POST /echo` returns the request body. There is no TLS.

The [Windows implementation](../../library/std/src/platform/windows/net_host.cf)
of [`std.net`](../../library/std/src/net.cf) switches modes with `ioctlsocket`
and waits for readiness with `WSAPoll`.

- Call `set_nonblocking(True)` on the listener. `try_accept()` returns a
  nonblocking stream or an empty stream with `fd == -1` if no peer is ready.
- `poll` skips entries with `fd == -1`. Read (1), write (2) and error or
  hangup (4) bits can coexist. A hung-up peer may have left data to read.
- `try_read` raises error 11 when it would block. An empty string means EOF.
  Advance the offset by the byte count from `try_write`. If it returns zero
  with data left, wait for write readiness.
- After `TcpStream.connect_nonblocking`, wait for write readiness or an error
  and call `finish_connect()` once, even if the connection succeeded immediately.

<a id="tea-源码归档"></a>

### Tea source archives

Use [`tea.exe update NAME --path DIR [--test]`](tea.md#switch-local-dependencies-with-tea-update)
to validate a local dependency change and refresh the lock.

Run `tea.exe pack [--deps] --to FILE` at the project root. Extract with
`tea.exe unpack ARCHIVE --to DIR`. Both commands require an existing parent
and a new destination. See the [PowerShell example](../../coffee/platform/windows/README.md#pack-and-unpack-source).

- [Default packing](../../coffee/tea/src/cmd_pack.cf) uses `coffee-pack 1 sha256`.
  It preserves the original `coffee.toml` and `.cf` and `.cfc` files under
  `src/`. Supply external dependencies separately.
- [`--deps`](../../coffee/tea/src/pack_deps.cf) writes `coffee-pack 2 sha256`.
  It bundles local build dependencies transitively under `vendor/<name>/`
  and rewrites manifest paths. The build entry and include directories must
  be under `src/`. Test dependencies are omitted.
- Both formats omit top-level `tests/`, `coffee.lock` and native libraries.
  Tea detects the format and checks SHA-256 and directory structure on unpack.
  Windows rejects reserved device names and case collisions. The digest
  detects corruption but cannot authenticate the publisher.

<a id="交付独立程序与宿主库"></a>

## Ship standalone programs and host libraries

The [C host example](../../coffee/ir/tools/winembed/README.md) uses the same
Coffee source for a standalone executable, a DLL and a static library.
From the repository root with `coffee2` and MinGW-w64 cross tools on `PATH`,
run the following command.

```bash
bash coffee/ir/tools/winembed/build.sh windows target/win64
```

`cf_embed.obj` is a Win64 COFF object. `libcf_embed.a` contains the
implementation and `libcf_embed.dll.a` is the DLL import library. MinGW-w64
`ar` creates the static archive independently of the driver's `--static`
option. Include [cf_embed.h](../../coffee/ir/tools/winembed/cf_embed.h) and
link either library. For hot replacement or loading CFL2 in an application,
use `cfjit.dll` instead.

On 2026-12-13, all three PEs exited with code 0 under Wine on x86-64 Linux.
The standalone program printed `Coffee on Win64: -17.25`. Each host checked
1,024 inputs. The export table contained only `cf_dot3` and `cf_clamp_i64`.
The static host imported no Coffee DLL. The same C host passed with the
Linux ELF shared library. Native Windows, MSVC and Windows ARM64 were untested.

<a id="条件选择验证"></a>

## Conditional selection checks

On 2026-12-13, `70cf7e496d95` compiled the [i64 conditional branch example](../../coffee/ir/tests/test_x86_mask_select_run.cf)
to Win64 after removing Linux-only failure printing. Disassembly showed
`cmove` and `cmovne`. The MinGW-w64 PE passed 4,096 inputs under Wine. The
Win64 calling convention also passed on Linux. COFF objects for 191
compatibility cases and both ABI optimization levels matched `059bace`.
That comparison did not rerun the PEs or test native Windows.

<a id="不依赖-wine-的组合检查"></a>

## Combined checks without Wine

On 2026-12-13, a build based on `dc27ead` combined private object elimination,
four-column fusion and the Win64 entry fix. It passed all 25 checks in
[test_coff.cf](../../coffee/ir/tests/test_coff.cf). Disassembly of the `-O2`
COFF object for [pe.cf](../../coffee/ir/tools/winabi/pe.cf) showed ordinary
`main` saving and restoring rsi, rdi and xmm6 through xmm15. Checking the
exit code alone would miss failures to preserve those registers.

[calls.cf](../../coffee/ir/tools/a64progs/calls.cf) printed `476651289955841`
and returned 11 on `x86_64-linux-ms`. MinGW cross-linking produced an
x86-64 PE32+ for Windows. This check did not run the PE.

<a id="在-linux-上跑-win64-pe"></a>

## Run Win64 PE files on Linux

The following runs on 2026-12-13 used Wine 10.0.

- With `875505394d1d`, both focused cases returned 73 with the output below.
  Their COFF objects and all 191 compatibility objects matched `97624085ac5c`
  byte for byte. The 191 compatibility PEs were not rerun.
- With bootstrapped compiler `97624085ac5c` and MinGW-w64 GCC 13-win32, both
  focused cases returned 73 and all 191 programs passed output and exit checks.
- Before the two optimizations landed, an isolated Win64 checkout ran the
  following checks with the `dc27ead` seed and again with only the entry fix.
  Both runs used MinGW-w64 GCC 13-win32 and gave identical results.

| Check | Result |
|---|---|
| COFF and cross-linking | MinGW linked successfully. The runner checked MZ, the PE signature, AMD64 machine type and PE32+ magic before starting Wine. |
| Focused Wine cases | `ir/tools/winabi/pe.cf` returned 73 at `-O0` and `-O2` and printed exactly `win64 1.25 -7 3.50 9.75 12345678901` without a newline. |
| Compatibility under Wine | All 191 literal `exits` cases in `compat/tests` passed checks of the low eight exit bits and combined standard output and error. Two uncaught errors returned 1 and wrote `[E1]: Error` followed by CRLF. |
| Native Windows | SDK smoke passed. Native stack protection, unwinding and debugger behavior remain unverified. |

The focused test covers seven mixed arguments, both floating-point widths,
an odd stack argument count, a hidden result pointer, a tuple on the stack,
large recursive frames, MSVCRT variadic calls and 64-bit integers. It also
checks string concatenation, destructor order on return and throw (21 and
2143), error codes and dynamic messages. These callbacks do not establish
leak freedom. Disassembly of `big` showed 27 page probes per frame at `-O0`.
At `-O2` the optimizer removed the large tuple.

<a id="复现"></a>

### Reproduce the checks

Start at the checkout root with the seed tools on `PATH` and a dedicated
empty `work` directory on disk. The commands build a separate compiler so
the checks exercise the backend under test. Stop after `test_coff` for a
local check requiring neither Wine nor MinGW.

```bash
set -e
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
mkdir -p "$TMPDIR"
cd coffee
I="-I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src"
coffee2 driver/src/main.cf -I driver/src -I rt/src $I -j 1 --verify --no-cc -o "$TMPDIR/coffee2-winfix"
C="$TMPDIR/coffee2-winfix"
"$C" ir/tests/test_coff.cf $I -j 1 --verify --no-cc -o "$TMPDIR/test_coff"
"$TMPDIR/test_coff"
"$C" ir/tools/winabi/pe.cf --target=x86_64-windows --emit-obj -O2 --verify -j 1 -o "$TMPDIR/pe.obj"
# Optional entry register check with MinGW objdump
x86_64-w64-mingw32-objdump -d -j '.text$main' "$TMPDIR/pe.obj"
"$C" ir/tools/wine_cases.cf -I driver/tools -I driver/src -I ld/src -I ir/src -I lexer/src \
    -j 1 --verify --no-cc -o "$TMPDIR/wine_cases"
```

Continue in `coffee/` in the same shell with Linux procfs and Wine. The
current runner uses the compiler's default linker. Selecting MinGW-w64 for
an individual cross-build requires `--dynamic`. Initialize a dedicated prefix
first so setup messages stay out of test output. Disable prompts to install
Mono and Gecko.

```bash
export HOME="$TMPDIR/home" WINEPREFIX="$TMPDIR/wine"
export WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml='
mkdir -p -m 700 "$HOME"
wine cmd /c exit 0
"$TMPDIR/wine_cases" "$TMPDIR/coffee2-winfix" --compat
```

Omit `--compat` for just the focused cases. The runner reuses `cross_run.cf`
and `cross_inputs.cf`, builds and runs cases serially and limits each child
to 120 seconds. On failure it exits nonzero and keeps the printed working
directory. Update the count and `compat_output` in `wine_cases.cf` when
compatibility cases or expected output change. Default tests and QEMU tools
do not invoke Wine. Restricted environments may need a separate mapping
for system runtime directories.

<a id="历史验证"></a>

## Earlier validation

Paths here are relative to `coffee/`. These checks covered Linux ABI comparisons
and cross-linking. They did not run on native Windows.

- **Calling convention.** `--target=x86_64-linux-ms` uses the Win64 convention
  in ELF, including startup and `cf_syscall` for `--static`. Under Linux,
  `ir/tools/winabi.py` ran 191 `compat` cases and 11 `a64progs/` examples
  with output identical to System V. `ir/tools/winabi/run.sh` tested calls
  in both directions with GCC `__attribute__((ms_abi))` functions.
- **Objects.** `ir/tests/test_coff.cf` reads headers, sections, symbols,
  strings and relocations from the bytes. `llvm-objdump`, `lld-link` and
  MinGW `ld` accepted the objects. The compiler's 1,583 functions fit in one
  COFF object. All references resolved except POSIX functions such as `fork`
  and `clock_gettime`. `winabi.py link` linked all 191 cases.

<a id="调用约定win64"></a>

## Win64 calling convention

| Feature | x86-64 System V | Win64 |
|---|---|---|
| Integers and pointers | rdi, rsi, rdx, rcx, r8, r9 | rcx, rdx, r8, r9 |
| Floating point | xmm0 through xmm7, counted separately | xmm0 through xmm3 **by position**. Argument three uses r8 or xmm2 regardless of earlier types. |
| Remaining arguments | Eight-byte stack slots | Stack slots with 32 bytes of caller-reserved shadow space below them |
| Hidden aggregate result pointer | rdi | rcx, consuming the first position |
| Variadic calls | `al` holds the number of xmm registers used | Also copy floating-point values in the first four positions to the corresponding integer registers |
| Callee saves | rbx, rbp, r12 through r15 | Additionally rsi, rdi and xmm6 through xmm15 |

All functions use Win64 argument positions. In `gen_x86_fun.cf`, `g_win_entry`
makes **`main` and exported `c def` functions** preserve rsi, rdi and xmm6
through xmm15. The MinGW C runtime calls ordinary `main` even without a DLL
export. These prologues push two extra registers and reserve 160 bytes at the
bottom of the frame for `movups` saves. The epilogue restores the vectors
before popping registers. Internal functions use Coffee's caller-save
convention. The same rules apply to `x86_64-linux-ms`.

`target_x86.cf` supplies `tg_win64()`, `tg_int_args()`, `tg_xmm_args()` and
`tg_shadow()`. In `gen.cf`, `int_reg(k)` selects the register for position
`k`. In `gen_x86_call.cf`, `g_do_call` computes positions before placing
arguments according to `g.al`.

The caller reclaims shadow space with the stack arguments. An odd stack
argument count needs eight bytes of padding to keep rsp 16-byte aligned at
the call. The register write mask `g_site_mask` uses r8 and r9 for positions
three and four. For allocations larger than a page, the prologue repeatedly
executes `sub rsp, 4096` and reads `[rsp]`. The final allocation is at most
4,096 bytes to avoid skipping a guard page.

<a id="coff-对象irsrccoffcf"></a>

## COFF objects

In [coff.cf](../../coffee/ir/src/coff.cf), `write_coff(o, a)` takes the same
`Obj` and `Asm` as `write_elf`. Each function gets a `.text$<name>` section
so `--gc-sections` or `/opt:ref` can discard unused functions. Section names
longer than eight bytes go in the string table with `/offset` in the header.

For a non-incremental Windows object, `--coff-order=source` selects
`.text$hhhh$<name>`. The four hexadecimal digits give the zero-based
emission index within that object. This keeps nearby functions together
when LINK sorts suffixes. The order can differ from declaration order
after lowering. Objects linked together may interleave. Symbols, function
bytes and relocations retain their original meaning. The MSVC JIT build
uses this option for its Coffee core. The default remains `.text$<name>`.

`.rdata` includes a 256-byte zero block and strings. Writable data goes in
`.data`. The first two symbol records are the `.rdata` section symbol and
its auxiliary record. Symbols from `Obj` follow in order at `2 + k`, as for
ELF. Relocations map the generator's `.rodata` symbol 1 to 0. With `--pic`,
`.drectve` lists `/EXPORT:` directives for exported `c def` functions.

| Code generator | COFF |
|---|---|
| `R_X86_64_PLT32`, `R_X86_64_PC32` | `IMAGE_REL_AMD64_REL32` (4). The instruction stores the ELF addend plus four. |
| `R_X86_64_32` | `IMAGE_REL_AMD64_ADDR32` (2) |
| `R_X86_64_64` | `IMAGE_REL_AMD64_ADDR64` (1) |

More than 65,534 relocations in one function require
`IMAGE_SCN_LNK_NRELOC_OVFL`. The section limit is 65,279.

<a id="还没有的"></a>

## Limitations

- **Unwinding.** Without `.pdata` and `.xdata`, SEH and debugger stack walks
  cannot reliably cross generated frames. Ordinary execution needs neither.
  The offset base for `UWOP_SAVE_XMM128` with a frame pointer still needs
  verification on native Windows.
- **Debug information.** COFF output lacks `.cf_lines` and DWARF.
- **Runtime.** The standalone worker can contain plugin exits and crashes.
  Windows lacks exception traps and a Coffee runtime for `--static`.
- On Windows x86-64, `--sandbox` rejects imports and applies Job Object limits. Linux also verifies machine code. The Windows worker retains file and network permissions.
