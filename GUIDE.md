# Coffee language and toolchain guide

[简体中文](GUIDE.zh-CN.md) · [Project home](README.md)

[Resources](#borrowing-modifying-and-moving-resources) · [Files and JSON](#files-and-json) · [Errors](#typed-errors) · [Tools](#building-and-using-the-toolchain) · [Embedding](#embedding-cfjit)

Write Coffee code in `.cf` files and save project settings in `coffee.toml`.
Indentation marks each block. The compiler checks types before execution.
The self-hosted compiler generates machine code directly for x86-64, AArch64
and 64-bit RISC-V. Declare C functions in `.cfc` files to call them from Coffee,
or use `c def` to export Coffee functions to C.

[Syntax](SYNTAX.md) · [Documentation](docs/README.md) · [Standard library](library/std/README.md) · [Compiler source](coffee/) · [Contributing](CONTRIBUTING.md)

| Platform | Compilation and execution | Project and editor tools |
| --- | --- | --- |
| Linux x86-64, AArch64 and RV64 | ELF, native linking, JIT, standalone worker and sandbox | [Tea](docs/reference/tea.md), [cflsp](coffee/lsp/README.md) and x86-64 profiling tools |
| [Windows x86-64 preview](coffee/platform/windows/README.md) | Built-in PE linker, JIT, DLL for embedding and standalone worker with timeouts | Tea, cflsp, COFF linking with cfld and process totals with cfprof |
| [macOS Intel and Apple silicon](coffee/platform/macos/sdk/README.md) | Built-in Mach-O linking and trusted in-process JIT | Tea, cflsp, Mach-O linking with cfld and process totals with cfprof |

## Download and verify

Choose the [v0.13.1 SDK](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1) for the machine that runs Coffee. The [archive list](docs/releases/v0.13.1.md#downloads) covers Linux x86-64, AArch64, RV64 and RV64 with RVA23, Windows x86-64, and macOS on Intel and Apple silicon. Keep each SDK together. When upgrading, note that Coffee can change interfaces and module formats.

Download the matching `.sha256` file and verify the checksum before extraction. On Linux x86-64, run

```bash
sha256sum -c coffee-v0.13.1-linux-x86_64.tar.gz.sha256
tar -xzf coffee-v0.13.1-linux-x86_64.tar.gz
cd coffee-v0.13.1-linux-x86_64
export PATH="$PWD/bin:$PATH"
```

On a Mac, use `macos-aarch64` for Apple silicon or `macos-x86_64` for Intel. The binaries have ad hoc signatures and no Apple notarization. For Apple silicon, run

```bash
shasum -a 256 -c coffee-v0.13.1-macos-aarch64.tar.gz.sha256
tar -xzf coffee-v0.13.1-macos-aarch64.tar.gz
cd coffee-v0.13.1-macos-aarch64
./smoke.sh
export PATH="$PWD/bin:$PATH"
```

On Windows, compare `Get-FileHash .\coffee-v0.13.1-windows-x86_64.zip`
with the digest, extract the entire ZIP and run `.\smoke.cmd` in the SDK
directory. See [how to reproduce the bootstrap and timings](docs/explanation/performance.md#reproduce-the-bootstrap)
or [report a result](https://github.com/nostalgiatan/coffee/issues/new/choose).

The [experimental Linux targets](docs/architecture/targets.md) are
`loongarch64-linux`, `ppc64le-linux` and `mips64el-linux`. They support
integer arithmetic, branches, loops, direct calls within a module and recursion.
They can emit static ELF executables and a limited set of scalar objects for
linking with LLD. They lack the Coffee runtime, JIT and bootstrap support.

<a id="第一个程序"></a>

## Your first program

Save this as `hello.cf`. It prints `count = 2`.

```coffee
def main() -> int:
    count = 0
    for i in 0..4:
        if i != 0 and not i == 2:
            count += 1
    print(f"count = {count}\n")
    return 0
```

On Linux or macOS, start at the extracted archive root with `bin` on `PATH`.
On Linux you can also use a [source build](#linux) from the repository root. The driver loads the standard library on demand
when it sees a direct call to `print(...)` with no binding in scope.

```bash
coffee2 hello.cf -I library/std/src -j 1 -o hello
./hello
```

On Windows, run these commands in PowerShell from the toolkit directory with
the `hello.cf` above. The built-in linker creates the executable without
MinGW-w64. The toolkit comes with a different `hello.cf` you can also run.

```powershell
.\coffee2.exe hello.cf -I library/std/src --no-cc -o hello.exe
.\hello.exe
```

- The first assignment to an unbound name inside a function creates a local variable. To give it an explicit type, write `let count: int = 0`. Later assignments use `count = 1`.
- The range `0..4` excludes 4. Use `if`, `elif` and `else` for branches.
- From highest to lowest precedence, the operators here are comparisons, `not`, `and` and `or`. Boolean literals are `True` and `False`.
- Use `#` for line comments and `/* ... */` for block comments.

Import selected names with `from std import println, eprintln as warn` or
use a wildcard with `from std.numbers import *`. To bind a module alias,
write `import std.strings as strings` and call `strings.trim(&text)`.
The `of c` suffix in `from libc import printf of c` is specific to C imports.

<a id="读取修改和转移资源"></a>

## Borrowing, modifying and moving resources

```coffee
class User:
    name: str

    def rename(mut self, name: str):
        self.name = clone name

def size(user: User) -> int:
    return len(user.name)

def save(take user: User) -> int:
    return size(user)

def main() -> int:
    user = User(name="Ada")
    before = size(user)
    user.rename("Coffee")
    return before + save(user)
```

This program returns 9. The first call to `size(user)` borrows `user` for
reading, so the caller can still rename it afterward. The method declares `mut self`
to write a field and uses `clone` to store an independent copy of the borrowed
string. The `take user` parameter gives `save` ownership of `user`.
The caller can no longer read `user` after `save(user)`.

Construct an instance with parentheses and name each field, as in
`User(name="Ada")`. A class without fields uses `Marker()`. Both static
and instance methods use dot notation.

A shared reference (`&T`) disallows field writes, buffer element updates
and calls to `mut self` methods. Use `mut x: T` to change the caller's value.
For example, a `mut name: str` parameter lets you rebind the string with
`name = "Coffee"`. For an explicit mutable reference, write `&mut T` as the
type and `&mut value` as the expression. See [Parameters and borrowing](SYNTAX.md#参数与借用).

<a id="文件与-json"></a>

## Files and JSON

```coffee
from std.fs import File
from std.json import Json

class Config:
    port: int

def load(path: str) -> Config raises Error:
    with File.open(path)? as file:
        text = file.read()?
        return Json.parse<Config>(text)?

def main() -> int:
    try:
        config = load("config.json")
        print(f"{config.port}\n")
        return 0
    except Error as err:
        print(f"{err.message}\n")
        return 1
```

Put `{"port":8080}` in `config.json` in the working directory. The program
prints `8080`. The `with` block closes the file on normal completion, early
return or error propagation. You cannot move the file out of its binding.
The compiler calls the `File` destructor, `__drop__(self) -> void`,
automatically. Calling it manually is an error. Files and objects that own
files cannot be cloned.

`Json.parse<T>` decodes ordinary classes, concrete instances of generic classes,
variable-length buffers (`buf<T>`) and fixed-length arrays (`[T; N]`). Fields
and elements can also be `str`, `int`, `float` or `bool`. For example,
`Json.parse<buf<Config>>(text)?` reads a list of configurations. Every cycle
in a recursive model must pass through a `buf<T>` that can end the recursion
with an empty array. See [JSON decoding support](coffee/driver/JSON_DECODE.md).

For large files and pipes, use [LineReader](library/std/README.md#流式逐行读取)
to limit bytes per line and filter as you read. The [JSONL example](library/std/examples/jsonl_filter.cf)
reads standard input and selects records where `keep` is true. Choose another
field with `--field 有效` or use `--field 价 --equals -1.5` for an
[exact JSON scalar comparison](library/std/JSON.md#标量比较). It preserves
source line numbers in the output and reports malformed lines before continuing.

<a id="使用完整的命令行工具"></a>

### Filter JSONL with cfquery

[cfquery](apps/cfquery/README.md) is a complete Tea project written in Coffee.
It filters JSONL from files and pipes. This Linux example prints `2` because
the numbers `2` and `20e-1` match, while the string `"2"` does not.

```bash
(cd apps/cfquery && tea test -j 1 && tea build -j 1)
printf '%s\n' '{"level":2}' '{"level":"2"}' '{"level":20e-1}' |
  apps/cfquery/target/build/cfquery --field level --equals 2 --count
```

The Windows toolkit includes `cfquery.exe`. On Linux or Windows, use
[`tea pack --deps`](docs/reference/tea.md#连同依赖离线复建) to bundle an
application and its transitive source dependencies. Linux and Windows can
build from the same unpacked project directory.

<a id="在本机运行-http-服务"></a>

### Run a local HTTP server

[cfserver](apps/cfserver/README.md) uses [`std.net` and `std.http`](library/std/README.md#tcp-和-http)
for a health check and a binary echo endpoint. On Linux, run this from the
repository root.

```bash
(cd apps/cfserver && tea build -j 1 && target/build/cfserver --port 8080)
```

On Windows, run `.\cfserver.exe --port 8080` in the toolkit directory.
Open `http://127.0.0.1:8080/health` in a browser to see `ok`. A `POST` to
`/echo` with a `Content-Length` header returns the original bytes. The server
listens only on the loopback address, handles up to 32 concurrent connections
using nonblocking TCP and serves up to 100 ordered requests per connection
with HTTP keep-alive. Use `Connection: close` to stop after a reply. The example serves plain HTTP. If the port is busy, use `--port 0` and read the
address printed at startup.

### Schedule tasks and connect to services

Start with [two tasks](docs/reference/async.md) to see how `await` yields
to the scheduler. To keep that thread responsive, wait for readiness
before nonblocking I/O. The [HTTP client and WebSocket server](library/std/README.md#tcp-and-http)
are synchronous APIs. For HTTPS, install the [optional TLS package](library/tls/README.md)
on Linux. The [rule service](apps/cfrules/README.md) shows how to hot-reload
trusted local JIT code while keeping a working version available.

<a id="类型化错误"></a>

## Typed errors

```coffee
class InputError of Error:
class ZeroDivisor of InputError:

def divide(a: int, b: int) -> int raises ZeroDivisor:
    if b == 0:
        raise ZeroDivisor(42, "division by zero")
    return a // b

def calculate(n: int) -> int raises InputError:
    return divide(84, n)?

def main() -> int:
    try:
        return calculate(0)
    except InputError as err:
        return err.code
```

This program returns 42. The `?` operator propagates a failure to the caller.
`raises InputError` allows `InputError` and its subclasses. A caller must
handle the full range declared by `calculate`, so catching only `ZeroDivisor`
is a compile-time error. Each `try` has one `except`, and the compiler checks
the nearest handler. Use `@catch(handler)` to supply a recovery value for
the whole function. See [Error handling](SYNTAX.md#异常处理).

<a id="构建与工具"></a>

## Building and using the toolchain

### Tools and platforms

Coffee 0.13.1 includes the toolchain manager. Some libraries and platform-specific tools require a source build.

| Goal | What to use |
| --- | --- |
| Switch SDK versions or pin one per project | Use [Tea's toolchain manager](coffee/tea/toolchain/README.md) from a packaged build. The selected SDK supplies the compiler and project commands. |
| Read tokens and syntax trees in an editor | Build [libtea](coffee/tea/lib/README.md) with the `frontend` feature group. It parses source without running it. |
| Run a trusted source unit | Threaded Linux, macOS and Windows builds from this checkout provide [`cfjit_load_source`](coffee/jit/windows/source.md). Check its capability and export. For the 0.13.1 threaded SDK, build a CFLIB first. |
| Inspect compiler timings | Capture `coffee2 --time=trace` output and [read the trace offline](coffee/prof/README.md#analyze-compiler-phases-offline). Linux includes the reader in `cfprof`. On Windows and macOS build it separately. |

### Linux

The repository includes a static seed compiler for x86-64 and AArch64 Linux.
Run these commands from the repository root to build the toolchain. If a
development branch uses syntax the seed cannot parse, start with a matching
version of `coffee2`.

```bash
coffee/driver/tools/build-from-seed.sh target/coffee-seed
export PATH="$PWD/target/coffee-seed:$PATH"
```

| Command | Purpose |
| --- | --- |
| `coffee2 input.cf -o prog` | Compile and link a program. |
| `coffee2 input.cf --emit-obj` | Emit an object file without linking. |
| `coffee2 plugin.cf --shared -o libplugin.so` | Build a shared library with Coffee's linker. |
| `coffee2 plugin.cf --pic --emit-obj -o plugin.o`, then `cfld --shared plugin.o -o libplugin.so` | Link one Coffee PIC object into an ELF shared library. |
| `coffee2 --inspect-lib plugin.cflib --json` | Read the [module inventory](docs/reference/ir-object.md#read-a-machine-readable-inventory), including explicit external symbols for runtime files. |
| `coffee2 --check-lib plugin.cflib --target=x86_64-windows --json` | Check every function for the destination target before deployment. Read JSON only on success. |
| `cfprof --json report.json -- ./prog` | Save a sampling report to a new file on Linux x86-64, AArch64 or RV64. Use a profiler matching the program's architecture. |
| `coffee2 input.cf --incremental target/obj -j 1` | Reuse valid objects on Linux or for closed native Windows and macOS applications. |
| `coffee2 input.cf --modules target/units -j 1 -o app` | Save a closed program as [checked units](docs/architecture/modular-bootstrap.md) for Linux, Windows or macOS. |
| `coffee2 --link-modules target/units --incremental target/slots -o restored` | Rebuild for the same target without the source files. |
| `coffee2 -c header.h` | Generate `.cfc` declarations from a C header. |
| `tea init hello` | Create a runnable project and test in the current directory without overwriting files. |
| `tea lock`, `tea lock --check` | Write or check the [local dependency lock](docs/reference/tea.md#tea-lock) for regular packages, test packages and selected native static libraries. |
| `tea pack --to FILE`, `tea unpack FILE --to DIR` | [Distribute a source package offline](docs/reference/tea.md#版本与离线更新) and verify its SHA-256 digest before unpacking. |
| `tea update NAME --path DIR [--test]` | Check version constraints, change one dependency path and refresh the entire lockfile. |
| `tea lsp` | Start the [native language server](coffee/lsp/README.md) at the project root for diagnostics on unsaved files, Go to Definition and type-aware completion. |
| `tea fmt --check src/main.cf` | Check formatting. Omit `--check` to write changes. |
| `tea check --locked` | Check dependencies, compile the entry point and verify it without linking. |
| `tea std install --from library/std --to vendor/std` | [Install a standard library snapshot](docs/reference/tea-std-install.md) without changing the project manifest or overwriting an existing installation. |
| `tea deps --test` | List local source paths and the [link order for static C libraries](coffee/tea/NATIVE_DEPS.md). |
| `tea build`, `tea run` | Build or run the entry point in `coffee.toml`. |
| `tea test -j 1` | Run the package's tests one at a time. Add `--cache` for reproducible tests. |
| `tea prof --jit --seconds 5` | [Sample JIT code](docs/how-to/find-hot-spots.md) for up to five seconds on x86-64 Linux. Tea stores temporary maps in `target/prof/`. |

To try a complete project, start in an empty directory and run `tea init hello`,
`tea lock`, `tea test --locked -j 1` and `tea run --locked -j 1` in order.
The last command prints `Hello, Coffee!`. On Linux this example needs only
`tea` and `coffee2` on `PATH`. Tea scans directories for both the optional
test cache and the JIT cache. See the [Tea guide](docs/reference/tea.md).

The compiler includes an SSA optimizer and built-in ELF, PE and Mach-O linkers. Bootstrapping requires neither Rust nor LLVM.
In `int(N)+` and `float(N)`, `N` counts bytes. `int(4)+` corresponds to C `int`.

Run tests from the relevant package directory. This applies to both the
[compatibility suite](coffee/compat/) and [standard library tests](library/std/tests/).
Coffee also ships with [differential testing tools](coffee/driver/tools/differential.md)
and [lexer checks](coffee/lexer/tools/README.md) written in Coffee.

### Windows x86-64

A current Linux build of `coffee2` can cross-compile individual programs.
The [Windows compiler bootstrap](coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler) uses Coffee's PE linker. Building the full Windows toolkit also requires MinGW-w64 for the JIT and other host adapters.

```bash
coffee2 hello.cf -I library/std/src --target=x86_64-windows --no-cc -o hello.exe
coffee/platform/windows/build.sh target/win64
```

Copy the entire `target/win64` directory to Windows, open PowerShell in that
directory and run `.\smoke.cmd`. Then create and run a project in a new
directory.

```powershell
$tools = (Get-Location).Path
New-Item -ItemType Directory -Path demo
Set-Location demo
& "$tools\tea.exe" init demo
& "$tools\tea.exe" lock
& "$tools\tea.exe" check --locked
& "$tools\tea.exe" test --locked -j 1
& "$tools\tea.exe" run --locked
```

The last command prints `Hello, Coffee!` and leaves the executable at
`target/build/demo.exe`. Windows Tea supports `init`, `deps`, `fmt`, `lock`,
`pack`, `unpack`, `update`, `recover`, `check`, `build`, `run`, `test` and `lsp`. Use [tea recover](docs/reference/tea.md#tea-recover) in the original directory after an interrupted update. Linux and Windows can share a
`coffee.lock` for local source dependencies. Configure your editor to start
`tea.exe lsp --locked` at the project root to verify dependencies before
providing diagnostics, incremental edits, references, rename and [type-aware member completion](coffee/lsp/README.md#instance-members). See the
[Windows guide](docs/reference/windows-backend.md).

Windows `cfld.exe hello.obj -o hello.exe` links Coffee COFF objects. Use `coffee2.exe plugin.cf --shared -o plugin.dll` for DLLs. Run `cfprof.exe -- .\hello.exe` for elapsed time, CPU time and peak working set.

### macOS

The [Mac SDK](coffee/platform/macos/sdk/README.md) can test itself without the source tree. Run `./smoke.sh` from its root. To link an object use `cfld hello.o -o hello`. The wrapper invokes the driver's built-in Mach-O linker. Use `coffee2 plugin.cf --shared -o libplugin.dylib` for a dynamic library. Windows and macOS support process totals with `cfprof -- program`. The Linux sampling options are unavailable.

The Mac CLI runs `cfjit main.cflib` for a trusted zero-argument `main` returning `int` or `void`. The embedded JIT runs trusted modules in process only. It requires a host that allows executable JIT mappings. Sandbox, worker and process-job interfaces are unavailable.

<a id="嵌入-cfjit"></a>

### Embedding cfjit

Match the host headers, runtime and compiler version. When upgrading from 0.12.x, [rebuild runtime plugins](docs/reference/managed-runtime.md) before loading them. The new format records the dependencies the JIT needs for a first call.

On Windows, a [C host](coffee/jit/tests/win64/host.c) or a
[Coffee host](coffee/jit/tests/win64/coffee_host.cf) can load `cfjit.dll`.
Use `cfjit.exe --worker` to impose a timeout or keep a plugin exit or crash
from terminating the host. Run only trusted modules. Process isolation leaves
file and network permissions unchanged. See the [Windows examples](coffee/platform/windows/README.md).

On Linux, `cfjit prog.cflib` compiles and runs a module in memory. The CLI
accepts `--sandbox`. Use `cfjit --print-target` to see the running target.
With an RV64 build of the JIT, `qemu-riscv64 ./cfjit.riscv64 --print-target`
prints `riscv64-linux`. From a project, [Tea](docs/reference/tea.md#tea-jit)
can produce and run the matching runtime library in one command.

```bash
tea jit --runner qemu-riscv64 --jit ./cfjit.riscv64
```

Linux x86-64 and AArch64 SDKs include `include/cfjit.h`, `lib/libcfjit.a` and `lib/libcfjit.so`. Link C hosts with `-pthread`. Both Mac SDKs have the same layout with `libcfjit.dylib` in place of the shared object. On Windows the header, `cfjit.dll` and GNU import library `libcfjit.dll.a` are at the SDK root. Both RV64 packages ship the CLI only for JIT use. This checkout also offers a [MinGW static archive and an MSVC static build](coffee/platform/windows/README.md).

The five embedding SDKs built from this checkout include `bindings/python`, `bindings/rust` and `bindings/js`. Set `CFJIT_LIB_DIR` to the absolute library directory (the SDK root on Windows). Put `bindings/python` on `PYTHONPATH` or use `bindings/rust` as a local Cargo dependency. Windows Rust builds use `x86_64-pc-windows-gnu` with the supplied import library. See the [C, Python and Rust tests](coffee/driver/tests/sdk/installed.py) and [Linux library build script](coffee/jit/tools/build-lib.sh).

For JavaScript and TypeScript, import `bindings/js/cfjit.mjs` for direct calls or `bindings/js/cfjit_client.mjs` to connect to a local broker. Both ship with TypeScript declarations. See the [JS/TS guide](coffee/jit/bindings/js/README.md) or open `bindings/js/README.md` offline.

Linux hosts can use the [C API](coffee/jit/include/cfjit.h),
[Rust bindings](coffee/jit/bindings/rust/README.md) or
[Python bindings](coffee/jit/bindings/python/README.md). Both sets of bindings
support separate processes, persistent instances, hot replacement of modules
and batch execution. See [local setup](coffee/jit/bindings/README.md).
Bootstrapping the compiler requires neither Rust nor Python.

For trusted plugins, use [`cfjit_call_i64v` or `cfjit_call_void`](coffee/jit/include/cfjit.h)
to call a named export on the current thread with zero to eight i64 arguments.
Different instances can execute concurrently. Within one instance, calls may
overlap when static analysis proves the exports stateless. Register a callback
with `cfjit_register_parallel` only if it is reentrant and thread-safe.
Access to module state, ordinary callbacks, loading and replacement require
exclusive access. While calls are active, conflicting operations return `-6`
and unload returns `-2`.

In a statically linked Coffee host, use [`cfjit_map_i64`](coffee/jit/tests/isolated/map.cf)
to apply a trusted, pure `i64(i64)` function to a batch on 1–16 threads in the
same process. The function cannot call back into the host. One thread manages
the instance and heap. For fault isolation, a single-threaded Linux host can
use [`cfjit_submit_i64v` and `cfjit_submit_void`](coffee/jit/tests/isolated/jobs.cf)
to run up to 16 snapshot jobs per instance in parallel. Wait for or cancel each
job before closing the instance.

To isolate exits and crashes, a single-threaded Linux host can call an
export synchronously in a child process. The `run` variants
also load the supplied module in the child, leaving the parent's module table
unchanged.

| Signature | Call a loaded module | Load and call a supplied `.cflib` module |
| --- | --- | --- |
| One i64 argument, returns i64 | `cfjit_call_i64_isolated` | `cfjit_run_i64_isolated` |
| 0–8 i64 arguments, returns i64 | `cfjit_call_i64v_isolated` | `cfjit_run_i64v_isolated` |
| 0–8 i64 arguments, returns void | `cfjit_call_void_isolated` | `cfjit_run_void_isolated` |

Status `0` means the call returned normally. Only a successful call writes
an integer result to `out`. None of these six calls has a timeout.

Multithreaded Linux hosts can use [`cfjit_run`](coffee/jit/README.md#choose-an-execution-mode).
Pass the path to a matching `cfjit` executable, the module bytes, export name
and limits. Each call starts a new process. Choose `CFJIT_WORKER` for trusted
native code or `CFJIT_SANDBOX` to verify machine code, reject host imports
and deny the guest access to standard streams. An early plugin exit returns
`-4`, a fatal signal or trap `-5`, a timeout `-7` and a sandbox rejection `-8`.

To call a named export in the sandbox from the command line, use a fresh
result path in a private directory. This [sample module](coffee/jit/tests/isolated/sample.cf)
adds 40 and 2. The worker writes `i64 42` to the new file `answer.txt`.

```sh
coffee2 coffee/jit/tests/isolated/sample.cf -j 1 --emit-lib=runtime -o sample.cflib
cfjit --worker --sandbox --mem=8 --timeout-ms=2000 sample.cflib two i64 answer.txt 40 2
```

A timeout terminates and reaps only the direct child. The sandbox heap limit
covers guest allocations only. For untrusted inputs, also enforce OS permissions
and resource limits. In an ordinary context, `cfjit_unsafe_sym` returns an unchecked
address. Keep the module loaded while using it. A managed context returns null. A plugin fault during an in-process call or batch can terminate
the host. See the [Coffee declarations](coffee/jit/include/cfjit.cfc) and
[calling constraints](coffee/jit/README.md#returning-plugin-failures-to-the-host).

The library supports up to 16 live instances. Each instance resolves names
independently. Keep the handles the library returns. Stale handles and module
handles from another instance are rejected. After replacement, unload the old
module only when no direct calls to its code remain. Closing an instance
releases all remaining modules. See [Instance lifetime and stress tests](coffee/jit/ISOLATION.md).

The [JIT benchmarks](coffee/jit/tools/bench-native.md) measure cold starts,
cache hits, computation time and peak memory separately. The [product roadmap](docs/architecture/jit-ecosystem.md)
covers the unified call API, concurrency across instances, language bindings
and developer tools.

## Bare-metal development

Save this function as `answer.cf`. The `c def` declaration gives your
startup code a callable symbol named `answer`.

```coffee
c def answer() -> int:
    return 42
```

```bash
coffee2 answer.cf --target=aarch64-none --emit-obj --verify -o answer.o
```

The compiler emits an ELF64 object for `aarch64-none`, `riscv64-none` or
`x86_64-none`. Supply the board startup code, linker script, peripheral
drivers and any runtime functions you use. The
[x86-64 QEMU example](https://github.com/nostalgiatan/coffee/tree/v0.10.1/coffee/driver/tests/bare)
boots and prints `CF42` over a serial port. ARM64 and RV64 have object and
link checks only. 32-bit Arm Cortex-M targets are unsupported.

<a id="当前限制"></a>

## Current limitations

- [LoongArch64, PPC64LE and MIPS64EL](docs/architecture/targets.md) support static scalar programs and a limited set of relocatable objects. Cross-object tests cover only calls between Coffee functions with fixed arity and 64-bit integer arguments and results.
- The Windows preview passed [native Windows SDK smoke tests](https://github.com/nostalgiatan/coffee/actions/runs/49186196182) on GitHub Actions and additional tests under Wine. The built-in PE linker supports multiple same-target Coffee COFF objects and selected imports from system libraries and `cfjit.dll`. Machine-code verification and the static runtime require Linux. Windows and macOS can [build native applications incrementally](docs/reference/cli.md#incremental-cache) or reuse compiled modules with `--link-modules DIR --incremental CACHE`. The Windows sandbox uses a Job Object. MinGW-w64 can also package precompiled functions as a [DLL or static library](coffee/ir/tools/winembed/README.md).
- [Portable targets](docs/reference/portable-targets.md) include Wasm with integer host calls, strings and buffers. Windows ARM64 has source-built compiler, Tea, LSP and trusted JIT previews. On macOS, `--no-cc` supports writable globals and [53 libSystem functions](coffee/ld/tests/mach-imports.md). Use Apple’s linker for other imports. FreeBSD and freestanding targets require host startup and linking.
- Dependencies must be local. Configure search paths with `-I` or `coffee.toml`. Interfaces use static dispatch, and anonymous functions cannot capture local variables. See [Project status](docs/explanation/status.md).

## License

Coffee is distributed under the [Apache License 2.0](LICENSE). See [NOTICE](NOTICE)
for attribution. Third-party components retain their own licenses.
