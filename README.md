<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee brand assets"></a>

# Coffee

[Download v0.13.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1) · [Language guide](GUIDE.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](LICENSE) · [Security](SECURITY.md) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee is a statically typed language with indentation for blocks and compile-time ownership checks. The compiler and JIT are written in Coffee and share a native code generator. On Linux, the seed in this repository builds the toolchain without a C compiler, Rust or LLVM.

> [!WARNING]
> Coffee is unstable. Any update can change interfaces or module formats. Pin a version you have tested and upgrade when you need to. [Moving to v0.13.0](docs/releases/v0.13.0.md) requires rebuilding unversioned and v1 runtime plugins from source.

See the [0.13.1 release notes](docs/releases/v0.13.1.md) and [platform requirements for Tea, libtea and cfprof](GUIDE.md#tools-and-platforms).

For a standalone program, start with [the first example](#第一个程序). To call Coffee from an existing application, try either approach below with the same function.

## Call Coffee from a host

[This pricing function](coffee/jit/tests/win64/plugin.cf) takes a quantity and a unit price in cents. It returns the total in cents. The `c def` declaration gives it the target platform’s C calling convention.

```cf
c def price(quantity: int, cents: int) -> int:
    return quantity * cents
```

For a fixed rule, compile the function into a shared library. If the rule changes while the application runs, load a `.cflib` module. Coffee generates the machine code in both cases.

These examples use the source tree. With the Linux x86-64 or AArch64 SDK, set `SDK` to its absolute path and `W="$SDK/bin"`. To [build the tools yourself](docs/how-to/build-the-compiler.md) instead, run this in Bash from the repository root.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

### Build a shared library directly

`coffee2 --shared` links this library with Coffee’s own linker. The build needs no C compiler. The host loads the finished library without a JIT.

```bash
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o libprice.so
```

On Windows x64, use `coffee2.exe coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o price.dll`. With a [macOS SDK](coffee/platform/macos/sdk/README.md), use `coffee2 coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o libprice.dylib`. Run this Python 3 example in the library directory. It prints `750` and `600`.

```python
import ctypes
import sys
from pathlib import Path

name = {"win32": "price.dll", "darwin": "libprice.dylib"}.get(sys.platform, "libprice.so")
library = ctypes.CDLL(str(Path(name).resolve()))
price = library.price
price.argtypes = [ctypes.c_int64, ctypes.c_int64]
price.restype = ctypes.c_int64
print(price(3, 250))
print(price(5, 120))
```

### Load a plugin with the JIT

In the same Linux shell, compile the function into a runtime module. `--check-lib` decodes the whole module and checks its target and entry signature. The explicit `-o` sets the filename. Without it, the default name includes the CPU and OS.

```bash
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify -O1 --emit-lib=runtime -o price.cflib
"$W/coffee2" --inspect-lib price.cflib --json
"$W/coffee2" --check-lib price.cflib --entry=price --signature='(i64,i64)->i64'
```

`--inspect-lib --json` reports the target, ABI, features and [explicit external symbols](docs/reference/ir-object.md#read-a-machine-readable-inventory) recorded in the module. Pass the destination to `--check-lib`, for example `--target=x86_64-windows`, to reject a [mismatched module](docs/reference/ir-object.md#check-a-library-before-transfer) before deployment.

To try the rule in a child process, use the `cfjit` executable from the seed build. The result path must be new. A successful call writes `i64 750`.

```bash
result_dir=$(mktemp -d)
"$W/cfjit" --worker --timeout-ms=5000 price.cflib price i64 "$result_dir/total" 3 250
cat "$result_dir/total"
```

### Reuse the JIT inside Python

Load the module once and reuse a context across orders. Save this code as `host.py`. Leaving the `with` block releases the module. Only run trusted plugins in process. A crash can terminate the host.

```python
from pathlib import Path
import cfjit

with cfjit.Context.owner_new() as ctx:
    ctx.load(Path("price.cflib").read_bytes())
    print(ctx.call_i64("price", 3, 250))
    print(ctx.call_i64("price", 5, 120))
```

The Linux x86-64 and AArch64 SDKs include `libcfjit.so` and the Python binding. From the directory containing `host.py` and `price.cflib`, run

```bash
PYTHONPATH="$SDK/bindings/python" CFJIT_LIB_DIR="$SDK/lib" python3 -B host.py
```

If you built from the seed, package the library with the [Linux build script](coffee/jit/tools/build-lib.sh). This step uses `cc` for threading, process management and unload hooks, plus `ar` and `objcopy`.

```bash
coffee/jit/tools/build-lib.sh "$W/coffee2" "$W/embed"
PYTHONPATH=coffee/jit/bindings/python CFJIT_LIB_DIR="$W/embed" python3 -B host.py
```

The results are again `750` and `600`. In Rust, [generate bindings from the declarations](docs/reference/managed-runtime.md#calling-from-a-host) and call `api.price(3, 250)?`. For hot replacement, a [managed context](coffee/jit/README.md#managed-contexts-on-linux) lets active calls finish on the old version before freeing its code.

### Load one trusted source unit inside the host

Use the Python binding and threaded library built from this checkout.
The published 0.13.1 libraries lack this entry. The host can compile
a self-contained unit in memory without launching `coffee2`.

```python
import cfjit

if not getattr(cfjit, "has_source", lambda: False)():
    raise RuntimeError("This SDK requires a precompiled CFLIB")

with cfjit.Context.owner_new() as ctx:
    ctx.load_source("c def twice(x: int) -> int: return x * 2\n")
    assert ctx.call_i64("twice", 21) == 42
```

In the default threaded library, independent contexts can parse, check and lower source concurrently. A managed context can generate machine code on demand. Build a CFLIB first for imports or multiple files. Use a supervised process for isolation or timeouts.

## First result and repeated calls

The one-function example above compiles at load time. Modules with at least 10 functions that meet the [call graph and signature requirements](docs/reference/managed-runtime.md#entry-driven-compilation) can defer compilation until the host selects an entry.

If you create a context per request, shutdown contributes to latency. [Compared with v0.13.0](docs/reference/managed-runtime.md#short-lived-contexts-and-direct-calls), creating a context, loading a 512-function module, calling one entry and closing took 272 µs instead of 362 µs at the median on Windows x64. The second run went from 380 to 282 µs. On Intel Macs the median also fell, but P99 rose by 16.2% and 5.8%.

For repeated calls, keep one generation pinned inside a `cfjit_with_scope` callback. Coffee 0.13.1 adds [direct calls for fixed signatures](docs/reference/managed-runtime.md#calling-from-a-host). In both Windows x64 runs, the median cost per call to a two-argument integer function fell from 9.50 to 4.08 ns. The native host timed batches inside an active scope, excluding initial compilation and Python overhead.

### Earlier comparison of on-demand compilation

The chart compares `0c67905` and `ac9aa5b` from module load to first result. Each round used 100 fresh managed contexts with a module of 2,048 exports already in memory. Timing excludes process startup, context creation and compilation from source.

![Median milliseconds from load to first result in two independent runs per platform](assets/benchmarks/managed-jit.svg)

For tight loops, `cfjit_with_scope` pins the module version across calls. On Linux x64 the native host took 89.145 and 70.408 ns per call at P50 to invoke a unary function by name. With a scope it took 5.771 and 4.169 ns. Each round measured 100 samples, each averaging 4,096 calls including scope entry and exit. Python binding overhead is outside this measurement.

Compiling on demand helps when the host uses a few entries. Calling all 100,000 exports without warmup took 171.6% and 168.2% longer in two Linux x64 runs. The [full report](docs/reference/managed-runtime.md#public-baseline-for-013-development) includes P95, P99, memory and shutdown times. See the raw [first-call](docs/reference/managed-timings.csv) and [native FFI](docs/reference/managed-scopes.csv) data.

<a id="第一个程序"></a>

## One job, three ways to pass it

Save this as `job.cf`. The program prints a job’s name, changes it and hands the job to a runner. Each signature tells you what the caller can still do with the job afterward. The compiler inserts cleanup code on return and on recoverable errors.

```coffee
class Job:
    name: str

    def rename(mut self, name: str):
        self.name = clone name

def show(job: Job):
    print(f"queued {job.name}\n")

def run(take job: Job):
    print(f"running {job.name}\n")

def main() -> int:
    job = Job(name="draft")
    show(job)
    job.rename("index")
    run(job)
    return 0
```

| Call | What the signature allows | Can the caller reuse `job`? |
|---|---|---|
| `show(job)` | `job: Job` borrows the resource for reading. | Yes |
| `job.rename("index")` | `mut self` permits changes. `clone name` gives the job its own string. | Yes |
| `run(job)` | `take job: Job` transfers ownership to `run`. | No |

Try adding `show(job)` after `run(job)`. The compiler flags the transfer with **E302** because a later read still needs the value.

### Run a prebuilt release

Download the archive and its matching `.sha256` file from [Releases](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1), verify the [digest](GUIDE.md#download-and-verify), and extract the archive. Place `job.cf` in the extracted directory.

**Linux** · x86-64, AArch64, RV64 or RV64 with RVA23

**macOS** · Intel or Apple silicon. The [Mac SDK](coffee/platform/macos/sdk/README.md) has ad hoc signatures and no Apple notarization. Its JIT bindings run trusted code in process.

```bash
./bin/coffee2 job.cf -I library/std/src -o job
./job
```

**Windows** · x86-64 preview, PowerShell

```powershell
.\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
.\job.exe
```

All three platforms print the same two lines.

```text
queued draft
running index
```

### Start a project with the 0.13.1 SDK

On Linux, put the extracted `bin` on `PATH` and keep `library` beside `bin`. You can then compile `job.cf` from any directory with `coffee2 job.cf -o job`, or start a project in an empty directory.

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

Use `tea help check` for options. [VS Code commands](editors/vscode/README.md) run project tasks in a trusted workspace. For live diagnostics, point your [LSP client](coffee/lsp/README.md) at `tea lsp`.

<details>
<summary>More language examples</summary>

### Run the sensor example from the source tree

The [sensor preview](library/std/examples/sensor_preview.cf) reads a JSON batch, rejects out-of-range `u16` samples, and caps a `clone` of the buffer while keeping the original available. Its generic byte counter uses `sizeof(T)`.

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

Use [`match` inside an expression](SYNTAX.md#match-语句), for example `scale(match ready: (True -> 10, False -> 0))`. An [async task](docs/reference/async.md) can keep an owned class or a nested buffer across a wait. If you cancel the task, Coffee releases the value it saved when it last suspended.

</details>

## Manage SDKs with Tea

With the 0.13.1 SDK, run `tea toolchain setup stable`. The manager is a native Coffee executable.
Online installs use WinHTTP on Windows and system libcurl on macOS and Linux. Linux needs an executable SDK store, glibc 2.34 or later, HTTPS-enabled `libcurl.so.4` and trusted CA certificates. Offline installs with `--archive` skip the HTTPS client.
Put the printed directory first on PATH. Use `tea toolchain doctor` to see
which SDK a project selects. The published v0.13.0 Tea predates this command.
Run `tea toolchain config` to locate your SDKs. Use `tea toolchain relocate`
with a new absolute path to copy and verify installed versions. The launcher
directory stays on PATH. See [configuration and rollback](coffee/tea/toolchain/README.md).

## SDK contents

All seven archives ship `coffee2`, `tea`, `cflsp`, `cfjit`, `cfld` and `cfprof`. On Linux, `cfld --shared plugin.o -o libplugin.so` links a single Coffee ELF object built with `--pic`. The two RV64 archives provide the JIT CLI. The other five also include the C header, native JIT library and Python and Rust binding sources. Builds from this checkout also ship [JS/TS](coffee/jit/bindings/js/README.md) in `bindings/js` on those five targets. See the [platform guide](GUIDE.md#download-and-verify) for archive names and [tool differences](GUIDE.md#building-and-using-the-toolchain).

## Further reading

- See the [C API](coffee/jit/include/cfjit.h) and [host bindings](coffee/jit/bindings/README.md) for calling conventions, borrowing and cleanup. On Windows x64, follow the [native build instructions](coffee/jit/README.md#building-and-checking-the-win64-jit-locally).
- The [CFL2 reference](docs/reference/ir-object.md) distinguishes portable libraries from target-specific runtime modules. Check the [platform limits](GUIDE.md#current-limitations) before distributing a library.
- [cfquery](apps/cfquery/README.md) filters JSONL records. [cfserver](apps/cfserver/README.md) serves HTTP requests locally. [cfrules](apps/cfrules/README.md) replaces a shipping rule while the service runs.
- To work on the compiler, start with the [pipeline](docs/reference/pipeline.md), [modular bootstrap](docs/architecture/modular-bootstrap.md) and [test guide](docs/how-to/run-the-tests.md).

[Performance history](docs/explanation/performance.md) · [JIT design](docs/explanation/jit-design.md) · [Syntax](SYNTAX.md) · [Standard library](library/std/README.md) · [Editor setup](coffee/lsp/README.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](NOTICE)
