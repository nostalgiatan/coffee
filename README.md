<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee brand assets"></a>

# Coffee

[Download v0.12.2](https://github.com/nostalgiatan/coffee/releases/tag/v0.12.2) · [Language guide](GUIDE.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

> [!WARNING]
> Coffee is still unstable. Any update may change language interfaces, host bindings or the module format. Pin the version your project uses and upgrade when you need to. Read the [release notes](docs/releases/v0.12.2.md) and retest your plugins with a matching compiler, runtime and bindings.

Coffee uses indentation for blocks and checks types and ownership at compile time. Its self-hosted compiler generates standalone native programs. You can also embed [`cfjit`](coffee/jit/include/cfjit.h) in an existing application to load and replace Coffee functions at runtime.

## Call Coffee from Python

Suppose your application needs an order total. [This plugin](coffee/jit/tests/win64/plugin.cf) takes a quantity and a unit price in cents. The `c def` declaration exposes the function with the C calling convention.

```cf
c def price(quantity: int, cents: int) -> int:
    return quantity * cents
```

This example uses the 0.13 development sources. On Linux, [build the tools from the seed](docs/how-to/build-the-compiler.md) first. Building the shared library requires a C compiler. The host uses Python 3. Run these commands from the repository root. The last command checks the full module and the entry signature.

```bash
W="$PWD/target/coffee-seed"
coffee/jit/tools/build-lib.sh "$W/coffee2" "$W/embed"
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify -O1 --emit-lib=runtime -o price.cflib
"$W/coffee2" --check-lib price.cflib --entry=price --signature='(i64,i64)->i64'
```

Save this as `host.py`. Both orders use the same context. Leaving the `with` block releases the module. Run only trusted plugins in process. A plugin crash can take down the host.

```python
from pathlib import Path
import cfjit

with cfjit.Context.owner_new() as ctx:
    ctx.load(Path("price.cflib").read_bytes())
    print(ctx.call_i64("price", 3, 250))
    print(ctx.call_i64("price", 5, 120))
```

```bash
PYTHONPATH=coffee/jit/bindings/python CFJIT_LIB_DIR="$W/embed" python3 -B host.py
```

The program prints `750` and then `600`. In Rust, [generate a binding from the declaration](docs/reference/managed-runtime.md#calling-from-a-host) and call `api.price(3, 250)?`. See also the [Windows build instructions](coffee/jit/README.md#building-and-checking-the-win64-jit-locally) and [C API](coffee/jit/include/cfjit.h).

## First result and repeated calls

The chart compares two development commits from module load to first result. Each round used 100 fresh managed contexts with a module of 2,048 exports already in memory. Timing excludes process startup, context creation and compilation from source.

![Median milliseconds from load to first result in two independent runs per platform](assets/benchmarks/managed-jit.svg)

For tight loops, `cfjit_with_scope` pins the module version across calls. On Linux x64 the native host took 89.145 and 70.408 ns per call at P50 to invoke a unary function by name. With a scope it took 5.771 and 4.169 ns. Each round measured 100 samples, each averaging 4,096 calls including scope entry and exit. Python binding overhead is outside this measurement.

Compiling on demand helps when the host uses a few entries. Calling all 100,000 exports without warmup took 171.6% and 168.2% longer in two Linux x64 runs. The [full report](docs/reference/managed-runtime.md#public-baseline-for-013-development) includes P95, P99, memory and shutdown times. See the raw [first-call](docs/reference/managed-timings.csv) and [native FFI](docs/reference/managed-scopes.csv) data.

## Embeddable plugins with `cfjit`

`cfjit` uses the Coffee compiler's backend to turn `.cflib` IR into machine code in memory. See [`cfjit.h`](coffee/jit/include/cfjit.h) for the C ABI and `coffee/jit/bindings/` for C, Rust, Python and JS/TS bindings.

Create a managed context with `cfjit_owner_new`. When you publish an update with `cfjit_owner_replace`, calls already in progress finish on the old version. The runtime frees the old mapping after its last reader returns.

Stateless exports can run in parallel. Plugins that modify shared state run exclusively. Use `cfjit_register_parallel` only for host callbacks that can run concurrently.

On Linux and Windows x86-64, `CFJIT_WORKER` runs the plugin in a separate process with a timeout. The [Windows sandbox](docs/releases/v0.12.2.md) uses a Job Object. Linux also supports W^X page protection and a linear-memory sandbox that verifies machine code (`CFJIT_SANDBOX` or `--sandbox` on the command line).

### Migrating to runtime v2

For 0.13 development builds, [rebuild unversioned and v1 runtime plugins](docs/reference/managed-runtime.md) from source. For eligible modules, loading still checks the whole file. The first call checks and compiles the requested function and its dependencies. This can save time when a host calls only a few exports. Calling every export can take longer.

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

## Quick start

### Build from source on Linux x86-64 or AArch64

From the repository root, run the seed build. It needs no host C compiler, Rust or LLVM.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

This builds `coffee2`, `cfjit`, `tea`, `cflsp`, and `cfprof` into `$W` and verifies a byte-identical fixed point.

### Run a prebuilt release

Download the archive and its matching `.sha256` file from [Releases](https://github.com/nostalgiatan/coffee/releases/latest), verify the [digest](GUIDE.md#download-and-verify), and extract the archive. Place `job.cf` in the extracted directory.

**Linux** · x86-64, AArch64 or RV64

```bash
./bin/coffee2 job.cf -I library/std/src -o job
./job
```

**Windows** · x86-64 preview, PowerShell

```powershell
.\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
.\job.exe
```

Both versions print the same two lines.

```text
queued draft
running index
```

### Start a project with the 0.12.2 SDK

The commands above also work with v0.10.1. For Linux 0.12.2, put the extracted `bin` on `PATH` and keep `library` beside `bin`. You can then compile `job.cf` from any directory with `coffee2 job.cf -o job`, or start a project in an empty directory.

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

Use `tea help check` for options. [VS Code commands](editors/vscode/README.md) run project tasks in a trusted workspace. For live diagnostics, point your [LSP client](coffee/lsp/README.md) at `tea lsp`.

### Run the sensor example from the source tree

The [sensor preview](library/std/examples/sensor_preview.cf) reads a JSON batch, rejects out-of-range `u16` samples, and caps a `clone` of the buffer while keeping the original available. Its generic byte counter uses `sizeof(T)`.

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

Use [`match` inside an expression](SYNTAX.md#match-语句), for example `scale(match ready: (True -> 10, False -> 0))`. An [async task](docs/reference/async.md) can keep an owned class or a nested buffer across a wait. If you cancel the task, Coffee releases the value it saved when it last suspended.

## Choose a starting point

For examples outside the SDK, use the source tree matching your compiler version.

| Goal | Example and tools |
|---|---|
| Build a command-line tool | [cfquery](apps/cfquery/README.md) filters JSONL one record at a time. [Tea](docs/reference/tea.md) builds, tests, and bundles projects for offline use. |
| Serve local HTTP requests | [cfserver](apps/cfserver/README.md) multiplexes 32 connections on one thread with nonblocking IPv4 TCP (loopback, without TLS). |
| Distribute a library | Publish [one `.cflib`](docs/architecture/cflib.md). The compiler links selected functions into Linux, Windows, and macOS programs and checks [class layouts and ownership transfers](docs/architecture/cflib.md#transfer-a-class-without-shipping-its-source) without source. On Linux, [Tea can publish a shared library and declarations](coffee/tea/README.md#build-a-linux-shared-library). |
| Schedule async work | [Suspend inside a loop](docs/reference/async.md#suspend-inside-a-loop) and retain strings, [generic resources](library/std/tests/test_async_generic_owner.cf), or [a borrow of a dynamically indexed element](library/std/tests/test_async_index.cf). [A `with` block](library/std/tests/test_async_with.cf) cleans up on cancellation. [Task groups](docs/reference/async.md#parent-owned-task-groups) wait for or cancel a subtree on one thread. |
| Connect to a service | Use [TCP](library/std/tests/test_tcp_ipv6_scope.cf) and [UDP](library/std/tests/test_udp_ipv6.cf) over IPv4 and IPv6 on Linux, Windows, and macOS. Resolve [A and AAAA records](library/std/src/dns.cf) or use the [HTTP client and WebSocket server](library/std/README.md#tcp-and-http). [HTTPS](library/tls/README.md) is an optional Linux package using OpenSSL 3. |
| Change a rule while serving requests | [cfrules](apps/cfrules/README.md) tests a replacement JIT module on Linux and keeps the previous rule if loading fails. |
| Edit a multi-file project | [cflsp](coffee/lsp/README.md) checks incremental edits, completes typed members, and finds or renames symbols across workspace folders on Linux, macOS, and Windows. [Tea](docs/reference/tea.md#switch-local-dependencies-with-tea-update) updates local dependencies, with [interrupted update recovery](docs/reference/tea.md#tea-recover) on Windows. |
| Add scripting to a host | [cfjit](GUIDE.md#embedding-cfjit) runs compiled modules in process or in a worker. Start with the [C API](coffee/jit/include/cfjit.h) or the [Windows SDK](coffee/platform/windows/README.md). |
| Embed a computation | [Export a WebAssembly function or a native object](docs/reference/portable-targets.md) for macOS, Windows ARM64, FreeBSD, or a host without an OS. |
| Explore the compiler | Follow [the compilation pipeline](docs/reference/pipeline.md), inspect [machine code](docs/how-to/emit-machine-code.md), or [run a test](docs/how-to/run-the-tests.md). |

Use [`when`](SYNTAX.md#compile-time-selection) to select imports before type checking. On Linux, `cfjit --print-target` shows the detected JIT architecture, and [Tea](docs/reference/tea.md#tea-jit) can run cross-target projects under QEMU with `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64`.

## Current limits

Package dependencies are local. Windows and macOS can [relink closed applications from modules](docs/architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o). ELF layout replay and the JIT machine-code sandbox require Linux. Windows x64 and ARM64 can link EXEs and [single-object DLLs](coffee/ld/tests/pe-shared.md) directly. The macOS linker handles writable globals and [49 libSystem calls](coffee/ld/tests/mach-imports.md) without the SDK. See the [platform details](GUIDE.md#current-limitations).

### Behavior in 0.12.2

| Area | What to expect |
|---|---|
| [Module compilation](docs/architecture/compilation-sessions.md) | Each IR unit owns its symbols and types. Units still share read-only syntax and address facts. Global initializers run in source order. |
| [Borrow checking](docs/reference/cli.md) | Linux incremental builds can use `-j` for concurrent ownership checks. Resident sessions and native Windows and macOS builds check these ranges serially. |
| [References across `await`](docs/reference/async.md) | Dynamic indices are evaluated once. A call may return a live reference across a wait only when the compiler can reconstruct one path to a saved owner. |
| [DNS](library/std/README.md#tcp-and-http) | A and AAAA lookups use UDP and share a deadline across aliases. Truncated replies fail. There is no TCP retry or built-in DNS cache. |

## Build and test history

[Modular bootstrap](docs/architecture/modular-bootstrap.md) rebuilds the compiler from 175 CFL2 libraries and one manifest (also verified on AArch64 and RV64 under QEMU). The [full Linux x86-64 compiler](docs/reference/profiles.md) is 2,278,896 bytes (1,931,176 bytes for the native-only build). Use `coffee/driver/tools/build-from-seed.sh DIR --modules-only` for local compiler edits.

In [30 paired runs](docs/architecture/performance-paths.md#local-work), a one-line edit to the compiler entry took 75.0 ms median (82.9 ms p95) in a [Linux build session](docs/architecture/compilation-sessions.md) vs 112.0 ms in a fresh process, producing byte-identical outputs. For separate [lexer/parser edits](coffee/driver/tools/check-component-edits.md), the compiler rebuilt 1 unit and reused 178.

In the [CFL2 benchmark](docs/explanation/performance.md#current-toolchain), 256 exports packed into 56,787 bytes with 1.118 ms median decoding.

An [extended CI run](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) verified 4,096 HTTP responses on each of Linux x86-64, Linux ARM64, and Windows x86-64, plus one million JIT calls on Linux x86-64.

Diagnostics report expected/actual types and first move sites (`coffee2 --diagnostics=json`, [`tea test --json`](docs/reference/tea.md#machine-readable-tests), [`--dev-link`](docs/architecture/compilation-sessions.md#development-linking)). See the [optimizer study](docs/architecture/optimizer.md) and [bootstrap reproduction guide](docs/explanation/performance.md#reproduce-the-bootstrap).

[Performance history](docs/explanation/performance.md) · [JIT design](docs/explanation/jit-design.md) · [Syntax](SYNTAX.md) · [Standard library](library/std/README.md) · [Editor setup](coffee/lsp/README.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](NOTICE)
