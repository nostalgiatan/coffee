# Coffee for Windows x86-64

[简体中文](README.zh-CN.md)

Extract the complete developer preview SDK to a writable folder and open
PowerShell there. The examples need only the bundled tools and Windows
system libraries.

For Python, Rust or JS/TS hosts, use the sources under `bindings`. See
`bindings/js/README.md` in the extracted SDK. Set `$env:CFJIT_LIB_DIR = $PWD.Path`
in the SDK root containing `cfjit.dll`.

To rebuild a closed application without its sources, keep just
`units/modules.manifest` and the matching `units/*.cflib` files.
The second command rebuilds the application and caches the validated native
objects and executable separately. If a library changes, the linker computes
a new PE layout.

```powershell
.\coffee2.exe hello.cf --modules units --no-cc -j 1 -o direct.exe
.\coffee2.exe --link-modules units --incremental slots -o rebuilt.exe
.\rebuilt.exe
```

<a id="编译和运行"></a>

## Compile and run

```powershell
.\coffee2.exe hello.cf --no-cc --verify -o hello.exe
.\hello.exe
.\coffee2.exe hello.cf --emit-lib=runtime --verify -o hello.cflib
.\cfjit.exe hello.cflib
.\smoke.cmd
```

Both the EXE and the Windows CFL2 module print `Hello from Coffee on Windows! 42`.
The smoke test rebuilds two example executables and four CFL2 modules, exercises
both embedding hosts and prints `Win64 smoke passed` on success. Save your
changes to the examples separately before running it.

`coffee2.exe` writes `a.exe` by default. Its built-in PE linker accepts Coffee
COFF objects and imports functions from MSVCRT, Kernel32, Shell32, Winsock 2
and `cfjit.dll` as needed. You can build these programs without MinGW-w64.
The linked programs use binary standard streams, so writing LF does not add CR.

- Select `--emit-obj`, `--emit-flat` or `--emit-lib=runtime` for other output formats.
  The compiler accepts Unicode paths, `-I DIR`, `--verify`, `-j 1` and `-O0`
  through `-O3`.
- Add `-I library/std/src` for the built-in `print` function. Keep the entire
  bundled `library/std/src` directory. Dependency locks cover all platforms.
  The library includes arguments, environment variables, files, subprocesses,
  clocks, encodings, JSON, IPv4 TCP, HTTP messages and `std.tasks`.

<a id="查询日志"></a>

### Link objects and measure one process

```powershell
.\coffee2.exe hello.cf --emit-obj --verify -o hello.obj
.\cfld.exe hello.obj -o linked.exe
.\cfprof.exe -- .\linked.exe
```

Windows `cfld` links one or more Coffee COFF objects into an x64 PE
executable. For ARM64 inputs, add `--target=aarch64-windows`. MSVCRT
imports are enabled by default. Pass `--import-lib=kernel32`,
`--import-lib=shell32`, `--import-lib=ws2_32` or `--import-lib=cfjit`
once per additional library. The same options work after
`coffee2 --link-objects` with `--no-cc`.

Windows `cfprof` starts the specified program directly, waits for it,
then prints elapsed, user CPU and kernel CPU times in microseconds,
peak working set in bytes and the exit code. It returns the program's
exit code, or 127 if the program could not start. Counters cover the
direct child only. Linux stack sampling and symbol options are unavailable.

Run `--version` on `coffee2`, `tea`, `cfjit`, `cfld`, `cflsp` and `cfprof`
to check that all six tools came from the same release.

### Query logs

`cfquery.exe` reads JSON Lines. This command prints `2` because the string
`"2"` does not match a numeric filter.

```powershell
'{"level":2}', '{"level":"2"}', '{"level":20e-1}' | .\cfquery.exe --field level --equals 2 --count
```

Use `--input FILE` for a UTF-8 file. Paths can contain spaces and Chinese
characters. The limit is 65,536 bytes per line. By default the tool reports
bad lines on standard error and skips them. Use `--strict` to stop on an error.

<a id="本地-http-服务"></a>

### Run a local HTTP server

Run `.\cfserver.exe --port 8080` in one PowerShell window. In another, run
`Invoke-RestMethod http://127.0.0.1:8080/health` to get `ok`. A POST to
`/echo` returns the original body bytes. With `--port 0`, use the address
printed at startup. Use `--once` to exit after one request.

`cfserver.exe` listens only on IPv4 loopback. It uses nonblocking `std.net`
sockets and `std.reactor` to handle up to **32 concurrent connections**. It stops
accepting new connections when all slots are busy. Up to 100 requests share
a connection. Pipelined responses stay in order. Receiving a request and
sending a response each have a five-second deadline. Use `Connection: close`
to end the session early. This local demo has no TLS.

For your own server, call `set_nonblocking(True)` on the listener and wait for
readiness with `poll`. If `try_accept()` returns a stream with `fd == -1`,
wait again. On a nonblocking stream, `try_read` raises error 11 when it would
block and returns an empty string at EOF. Advance the byte offset by the count
from `try_write`. If it returns zero with bytes left, wait for write readiness.

<a id="建立项目"></a>

## Create a project

```powershell
$tools = (Get-Location).Path
New-Item -ItemType Directory -Path demo
Set-Location demo
& "$tools\tea.exe" init demo
& "$tools\tea.exe" deps
& "$tools\tea.exe" doctor
& "$tools\tea.exe" fmt --check
& "$tools\tea.exe" lock
& "$tools\tea.exe" lock --check
& "$tools\tea.exe" check --locked
& "$tools\tea.exe" test --locked -j 1
& "$tools\tea.exe" build --locked
& "$tools\tea.exe" run
Set-Location $tools
```

Expect `Hello, Coffee!` and `demo/target/build/demo.exe`. Tea finds the
compiler and language server beside `tea.exe`. It supports local Coffee packages
with version constraints and builds the entire program in one process.

- `fmt` without `--check` writes changes. Avoid editing the file concurrently.
- `test` runs `tests/*.cf` or the relative paths you specify, one at a time.
  See `target/test/<name>/` for compile and run logs and exit status. An empty
  selection fails. Each test child has a 600-second timeout. Tea manages only
  the direct child. Use `tea test --cache` to reuse verified successes.
  Incremental builds remain unavailable.
- Use `tea.exe build --lib -j 1` to publish a self-contained `.cflib`.
  Static [binary dependencies](../../tea/README.md#static-portable-libraries-on-windows-and-macos)
  work with `check`, `build`, `run` and `test`. Shared binding is unavailable.
- Local source packages can share `coffee.lock` with Linux. Preserve manifest
  bytes, path spelling, line endings and dependency sources. `lock --check`
  verifies without writing. Use `--locked` with `check`, `build`, `run`, `test`
  or `lsp`. Review changes before refreshing a stale lock with `tea.exe lock`.

<a id="更新与恢复本地依赖"></a>

### Update and recover local dependencies

Run `tea.exe update NAME --path DIR` at the project root to switch an
existing dependency. Add `--test` for a test dependency. Tea validates the
whole graph before changing the path in `coffee.toml` and refreshing
`coffee.lock`. Allow only one writer.

If the process stops unexpectedly, keep all `.tea-update-*` files in place.
Run **`tea.exe recover`** with no arguments in the original project directory
under the original Windows account. Windows DPAPI protects the journal
without prompting and binds it to the volume, directory and journal file
identities. A copied journal or project cannot be used for recovery.

- If Tea verifies that an update finished, it keeps the update and removes
  the backups. If it verifies that only part of the update finished, it
  restores the previous files. If there was no lock before the update,
  recovery leaves no lock. Check an existing lock with
  `tea.exe lock --check` afterwards.
- Without `.tea-update-pending`, recovery succeeds and leaves stray files
  alone. If Tea cannot verify the journal or files, preserve them for
  inspection. A pending or unsafe journal blocks `init`, `update` and
  writing a new lock.

Tea flushes the staged files and journal before replacing either file.
The manifest and lock move separately. Recovery after physical power loss
is not guaranteed.

<a id="打包与解包"></a>

### Pack and unpack source

Run `tea.exe pack [--deps] --to FILE` in the project directory and
`tea.exe unpack ARCHIVE --to DIR` to extract it. Choose new names for both
the archive and the destination directory. Their parents must already exist.
Continue in the same PowerShell window from the SDK folder.

```powershell
Push-Location demo
& "$tools\tea.exe" pack --to demo.pack
& "$tools\tea.exe" pack --deps --to bundle.pack
& "$tools\tea.exe" unpack bundle.pack --to restored
Pop-Location
```

`demo.pack` preserves `coffee.toml` and the `.cf` and `.cfc` sources under
`src/`. With `--deps`, Tea rewrites manifests and puts local build dependencies,
including transitive ones, under `vendor/<name>/`. Keep the build entry and
include directories under `src/` for this mode. The demo has no dependencies.
Look for its restored source at `demo/restored/src/main.cf`.

Source-only bundles omit the top-level `tests/`, `coffee.lock` and native libraries.
With binary dependencies, the v3 bundle carries the `.cflib` leaves and a rewritten lock.
Tea detects the format on unpack and checks SHA-256. The digest detects
corruption but cannot authenticate the publisher.

<a id="编辑器设置"></a>

### Configure an editor

Set the language server command to the full path of `tea.exe` with argument
`lsp` and the project root as its working directory. You can also launch
`cflsp.exe -I src` directly. Both use standard input and output. Use local
drive-letter URIs and UTF-16 positions. UNC paths are unsupported.

The Windows server accepts incremental edits and analyzes documents
sequentially in its own process. It checks for cancellation before and
after analysis. A cancellation cannot interrupt analysis in progress.
Opening, editing or closing an import refreshes diagnostics in affected
documents. Find references and rename use [workspace folders](../../lsp/README.md)
for module-level symbols. Open documents override the files on disk.

Go to definition and name completion are available. Type a module alias and
`.` to list its top-level declarations. On an instance such as `item.`, the
server uses its inferred type to suggest fields and methods, including
inherited members and changes in unsaved dependencies.

<a id="运行可信插件"></a>

## Run trusted plugins

`cfjit.exe hello.cflib` runs a zero-argument `main` in the current process.
To keep the caller alive if a plugin exits, crashes or times out, run a
separate worker from the SDK folder.

```powershell
.\cfjit.exe --worker --timeout-ms=5000 plugin.cflib price i64 price.txt 3 250
Get-Content price.txt
```

Expect `i64 750`. The output path must be new on each run. Use a named entry
other than `main` with zero to eight signed 64-bit decimal integer arguments
and an `i64` or `void` result. The worker reports plugin exit, crash and
timeout with codes 14, 15 and 124 respectively. The parent manages only the
direct child. There is no timeout by default.

**Run only trusted modules.** The child retains your account's file and
network permissions. With `--worker --sandbox`, Windows x86-64 rejects
modules with imports and uses a Job Object to limit the worker to one
process. A positive `--mem=N` caps process memory in MiB. File and
network access still require separate OS controls. Linux also verifies
generated machine code.

The runner resolves only `malloc calloc realloc free memcpy memmove memset
memcmp strlen printf puts fflush` and `read write` (the underscored variants)
from the system MSVCRT. For other functions, use the DLL and register them in
the host. Linux and Windows CFL2 modules are incompatible. When cross-compiling
CFL2 on Linux, select `--target=x86_64-windows`. Windows omits the Linux
minimal runtime and does not support `syscall`.

<a id="嵌入应用"></a>

## Link from an MSVC host

The SDK includes `cfjit.lib` alongside `cfjit.dll`. Link the import library
and keep the DLL available at runtime. The Linux packaging script builds
the native `cfld` from the same sources to generate `cfjit.lib`.

For your own x64 library, run `cfld --implib api.dll api.def -o api.lib`.
Use a matching `LIBRARY api.dll` line, then `EXPORTS` and one named C
function per line, such as `price @1`. The command reads only the definition
file. Verify that the DLL actually exports those names before deployment.
Check `cfld --help` first if using an older SDK. Version 0.13.1 shipped the
import library but predates the command.

## Static embedding

### Coffee host without an external C toolchain

From the repository root, compile the [Coffee example](../../jit/tests/win64/static_source.cf)
with an x64 Coffee compiler. The script stages the serial JIT and builds
one program using the built-in COFF linker with an empty `PATH`.

```powershell
python -B coffee/jit/tools/build-serial.py --compiler "$env:COFFEE_SDK/coffee2.exe" --output out/serial --source --static-host coffee/jit/tests/win64/static_source.cf
./out/serial/cfjit-host-static.exe
```

The example imports `source_entry` from the source tree. It compiles a
trusted unit, rejects an invalid one and checks that the original function
still returns 42. Success exits with status zero. The executable needs
only Windows system libraries. It executes synchronously on one coordinator
and provides no worker, timeout or managed owner. To check both the import
table and execution on Windows, run
`python -B coffee/jit/tests/win64/check_static_source.py "$env:COFFEE_SDK/coffee2.exe"`.

### Threaded C host

For trusted in-process calls, link one copy of the threaded JIT into your
x64 host. The development SDK ships a MinGW archive and a C example.
From the extracted SDK directory, run

```sh
gcc -std=c11 -O2 -static static_host.c libcfjit-static.a -Wl,--stack,33554432 -o static_host.exe
./static_host.exe
```

For MSVC, use an x64 Developer PowerShell in the Coffee checkout and a
matching development SDK. Set `COFFEE_SDK` to its directory. Use a fresh
output directory and compile the host with the same `/MT` runtime.

```powershell
./coffee/jit/tools/build-win64.ps1 -Compiler "$env:COFFEE_SDK/coffee2.exe" -Output out/jit -Static
cl.exe /std:c11 /O2 /MT /Iout/jit coffee/jit/tests/win64/static_host.c out/jit/cfjit-static.lib /Fe:out/jit/host.exe /link /stack:33554432
./out/jit/host.exe
```

Both paths use Coffee's `cfld --archive` to index COFF definitions.
The native thread and process adapters still use the host C toolchain.
Keep the MinGW and MSVC archives separate. The example compiles a trusted
unit in memory, checks failed-load rollback, runs a four-worker map and
rejects a stale binding. It needs no `cfjit.dll` or compiler at runtime.
Snapshot calls and async jobs still need a matching `cfjit.exe` beside the
host. Static linking provides no isolation. Do not pass handles between
separately linked copies of the runtime.

## Embed Coffee in an application

A plugin that exits or crashes during an in-process call can terminate the
host. Check `cfjit_caps()` before choosing a mode. The x86-64 `cfjit.dll`
also supports snapshot calls and asynchronous jobs. Use `cfjit_run` with
a matching worker executable for a fresh process with a timeout. Select
`CFJIT_SANDBOX` to apply the Windows restrictions described above.

On Windows x64, timeout and cancellation now stop and reap the isolated worker tree. A timed-out wait returns -7 without changing the result. A callback already running inside the host must return before cleanup can finish. Use a fresh `cfjit_run` worker for a deadline independent of host callbacks.

| Example | Command | What to expect |
|---|---|---|
| C host with dynamic loading | `.\host.exe cfjit.dll first.cflib second.cflib` | Uses `LoadLibrary` and `GetProcAddress` to resolve the DLL functions at runtime. Checks independent instances, callbacks, concurrency, batches, replacement and unloading. Prints `ok` on success. |
| Coffee host linked to the DLL | `.\coffee_host.exe` | Calls `price(3, 250)` by name and prints `Coffee host: 750 cents`. Then checks that a bound call to `price(4, 250)` returns 1000 before closing the instance. |

Include `cfjit.h` in C or C++ and use `cfjit.cfc` in Coffee. Coffee can link
the DLL directly. MinGW hosts can use `libcfjit.dll.a`. Keep `cfjit.dll`
beside the executable at run time. The built-in PE linker supports all named
exports declared in this SDK's `cfjit.cfc`. Use `cfjit_caps()` to check which
execution modes the loaded DLL supports.

For repeated integer calls, bind once with `cfjit_bind_i64` and pass the
five-word key to `cfjit_call_bound_i64v`. The key needs no cleanup. Replace
or unload the module and the old key becomes invalid. Bind again before
calling the new module.

Create an instance, register any callbacks, load a module and call its
entries by name. Replacement keeps the old module alive. Unload it only after
all callers have finished using the old code. Closing the instance releases
all remaining modules. See the header for signatures, threading restrictions,
error codes and handle lifetimes.

Rebuild the Coffee host with
`.\coffee2.exe coffee_host.cf --no-cc --verify -o coffee_host.exe`.
To modify and rebuild the C example with MinGW-w64, run
`gcc -std=c11 host.c -o host.exe`.

<a id="从仓库构建"></a>
<a id="验证范围"></a>

## Validation scope

Earlier runs under Wine on Linux exercised the Windows x86-64 compiler, Tea,
language server, standalone runner and embedding library. The v0.10.0 ZIP passed
[smoke.cmd on a native Windows runner](https://github.com/nostalgiatan/coffee/actions/runs/49186196182),
including both embedding hosts. MSVC, structured exception handling and
debugger stack traces remain unverified.

## Build just the compiler without a C compiler

From a source checkout with a matching Linux or Windows compiler, run
the following in PowerShell 7. On Linux, unpack the committed seed and
give it execute permission first. Set `$compiler` to that file or the
path to a matching Windows compiler. Choose `aarch64` for Windows ARM64.

```powershell
./coffee/platform/windows/builtin/build.ps1 -Compiler $compiler -Cpu x86_64 -Output target/driver
```

The script clears PATH during compilation. It emits two Coffee COFF
objects and links them with the built-in PE linker. The file adapter
uses UTF-16 paths, binary I/O and non-inheritable descriptors. On a
matching Windows host, pass `-Compiler target/driver/coffee2.exe`,
`-Output target/rebuilt` and `-VerifyBootstrap` to compare two native
rebuilds against the original. Use a separate output directory.

On Linux, the x64 SDK build uses the same two objects and PE linker.
To build only the compiler from the repository root, run
`bash coffee/platform/windows/builtin/build.sh /path/to/coffee2 target/driver`.
Windows CI rebuilds the compiler from the extracted ZIP twice and checks
both digests against the shipped executable. Packaging the whole SDK
still needs MinGW-w64 for Tea, the language server and JIT tools.
