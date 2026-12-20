<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee brand assets"></a>

# Coffee

**A self-hosted, zero-LLVM language with a 500 KB embeddable native JIT.**

[Download v0.10.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.1) · [Language guide](GUIDE.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee pairs Python-like indentation syntax with compile-time ownership checks and deterministic cleanup—**no tracing GC, no LLVM, and no Rust or C compiler required to bootstrap on Linux**. Ship a standalone native executable, or embed [`cfjit`](coffee/jit/include/cfjit.h) into C, Rust, Python, or JS hosts to compile and hot-swap `.cflib` plugins at runtime.

- **4.03 MB full self-hosted toolchain** (`coffee2` 2.17 MB, `cflsp` 792 KB, `tea` 580 KB, `cfjit` 500 KB, `cfprof` 34 KB) with a ~15s 3-stage fixed-point bootstrap.
- **Sub-millisecond cold JIT startup** (0.63 ms median—14x faster than Python 3.11, 185x faster than Node.js v18 / V8) with `.cim` native image caching.
- **Near `gcc -O2` native throughput** across compute loops, with non-blocking generational hot reload (`cfjit_owner_replace`), automatic concurrency analysis, cross-platform worker isolation, and a verified Linux machine-code sandbox (`--sandbox`).

## Performance and footprint

Measured on Intel Xeon 6985P-C (Linux x86-64, 5-run median wall time, all outputs and exit codes verified 100% identical against GCC 12.2 `-O2 -march=x86-64` and Node.js v18.20 / V8). Naive recursion (`fib(38)`) is included for transparency—GCC converts one recursive branch into a loop (51 ms vs 126 ms in `cfjit`, 403 ms in V8). See [performance history](docs/explanation/performance.md) and [JIT design](docs/explanation/jit-design.md).

![Coffee cfjit benchmarks vs GCC -O2 and Node.js V8](assets/benchmarks/coffee_perf_benchmark.png)

![Coffee cold startup latency and self-hosted toolchain size](assets/benchmarks/coffee_startup_and_footprint.png)

<a id="第一个程序"></a>

## One job, three ways to pass it

Save this as `job.cf`. A function signature tells you whether a call reads, modifies, or takes a resource; the compiler inserts cleanup on return and on recoverable errors.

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

### 1. Bootstrap from source in ~15 seconds (Linux x86-64 / AArch64)

No host C compiler, Rust, or LLVM required:

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

This builds `coffee2`, `cfjit`, `tea`, `cflsp`, and `cfprof` into `$W` and verifies a byte-identical fixed point.

### 2. Run a prebuilt release

Download the archive and its matching `.sha256` file from [Releases](https://github.com/nostalgiatan/coffee/releases/latest), verify the [digest](GUIDE.md#download-and-verify), and extract the archive. Place `job.cf` in the extracted directory and run:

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

Both print:

```text
queued draft
running index
```

### 3. Try the 0.12.2 release candidate

The commands above work with v0.10.1. In a packaged **0.12.2** Linux build, put the extracted `bin` on `PATH` and keep `library` beside `bin`. You can then compile `job.cf` from any directory with `coffee2 job.cf -o job`, or start a project in an empty directory:

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

Use `tea help check` for options. [VS Code commands](editors/vscode/README.md) run project tasks in a trusted workspace. For live diagnostics, point your [LSP client](coffee/lsp/README.md) at `tea lsp`.

### What to try on master

The [sensor preview](library/std/examples/sensor_preview.cf) reads a JSON batch, rejects out-of-range `u16` samples, and caps a `clone` of the buffer while keeping the original available. Its generic byte counter uses `sizeof(T)`:

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

Use [`match` inside an expression](SYNTAX.md#match-语句), for example `scale(match ready: (True -> 10, False -> 0))`. An [async task](docs/reference/async.md) can keep an owned class or a nested buffer across a wait; if cancelled, Coffee releases the value saved at its last suspension.

## How Coffee differs

| If you use… | What changes in Coffee |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | Keep indentation, `def`, and simple assignments. Coffee checks types before execution and emits native code—a standalone program needs no Python installation. |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Passing a Rust `String` by value moves it. An ordinary Coffee resource parameter borrows by default; declare `take` to receive ownership. Explicit `&T` and `&mut T` remain available. |
| C | Keep a [C interface](docs/how-to/link-a-c-library.md) for existing libraries. `with` and `__drop__` release owned resources on early returns, and the compiler checks [typed errors](GUIDE.md#typed-errors) propagated with `?`. |

## Embeddable plugins with `cfjit`

`cfjit` loads `.cflib` IR modules directly into memory using the compiler's own optimizing backend and exposes a compact C ABI ([`cfjit.h`](coffee/jit/include/cfjit.h)) with in-tree bindings for **C, Rust, Python, and JS/TS** (`coffee/jit/bindings/`):

- **Non-blocking hot reload:** Managed contexts (`cfjit_owner_new` / `cfjit_owner_replace`) publish updated modules without stalling in-flight calls and reclaim retired mappings once their last reader returns.
- **Automatic concurrency:** Pure/stateless exports and reentrant host callbacks (`cfjit_register_parallel`) run concurrently across threads; stateful plugins automatically execute exclusively.
- **Isolation & sandboxing:** Linux and Windows x86-64 DLLs support isolated worker processes (`CFJIT_WORKER`) with timeouts. On Linux, `cfjit` also provides W^X page separation and a verified linear-memory machine-code sandbox (`CFJIT_SANDBOX`).

## Choose a starting point

Use the [v0.10.1 source tree](https://github.com/nostalgiatan/coffee/tree/v0.10.1) for examples and tests outside the download archives.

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

Package dependencies are local. Windows and macOS can [relink closed applications from modules](docs/architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o). ELF layout replay and the JIT machine-code sandbox require Linux. Windows x64 and ARM64 can link EXEs and [single-object DLLs](coffee/ld/tests/pe-shared.md) directly; the macOS linker handles writable globals and [49 libSystem calls](coffee/ld/tests/mach-imports.md) without the SDK. See the [platform details](GUIDE.md#current-limitations).

### Limits in the 0.12.2 release candidate

| Area | What to expect |
|---|---|
| [Module compilation](docs/architecture/compilation-sessions.md) | Each IR unit owns its symbols and types. Units still share read-only syntax and address facts. Global initializers run in source order. |
| [Borrow checking](docs/reference/cli.md) | Linux incremental builds can use `-j` for concurrent ownership checks. Resident sessions and native Windows and macOS builds check these ranges serially. |
| [References across `await`](docs/reference/async.md) | Dynamic indices are evaluated once. A call may return a live reference across a wait only when the compiler can reconstruct one path to a saved owner. |
| [DNS](library/std/README.md#tcp-and-http) | A and AAAA lookups use UDP and share a deadline across aliases. Truncated replies fail; there is no TCP retry or built-in DNS cache. |

## Evidence you can reproduce

- **Byte-identical modular bootstrap:** [Modular bootstrap](docs/architecture/modular-bootstrap.md) rebuilds the compiler from 175 CFL2 libraries and one manifest (also verified on AArch64 and RV64 under QEMU). The [full Linux x86-64 compiler](docs/reference/profiles.md) is **2,278,896 bytes** (native-only: **1,931,176 bytes**). Use `coffee/driver/tools/build-from-seed.sh DIR --modules-only` for local compiler edits.
- **Fast incremental sessions:** In [30 paired runs](docs/architecture/performance-paths.md#local-work), a one-line edit to the compiler entry took **75.0 ms** median (**82.9 ms** p95) in a [Linux build session](docs/architecture/compilation-sessions.md) vs **112.0 ms** in a fresh process, producing byte-identical outputs. Independent [lexer/parser edits](coffee/driver/tools/check-component-edits.md) compiled **1 unit and reused 178**.
- **Compact IR decoding:** In the [CFL2 benchmark](docs/explanation/performance.md#current-toolchain), 256 exports packed into **56,787 bytes** with **1.118 ms** median decoding.
- **Load-verified CI:** An [extended CI run](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) verified **4,096 HTTP responses** on each of Linux x86-64, Linux ARM64, and Windows x86-64, plus **one million JIT calls** on Linux x86-64.
- **Structured tooling:** Diagnostics report expected/actual types and first move sites (`coffee2 --diagnostics=json`, [`tea test --json`](docs/reference/tea.md#machine-readable-tests), [`--dev-link`](docs/architecture/compilation-sessions.md#development-linking)). See the [optimizer study](docs/architecture/optimizer.md) and [bootstrap reproduction guide](docs/explanation/performance.md#reproduce-the-bootstrap).

[Syntax](SYNTAX.md) · [Standard library](library/std/README.md) · [Editor setup](coffee/lsp/README.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](NOTICE)
