&lt;a href=&quot;https://github.com/nostalgiatan/coffee/tree/master/assets/brand&quot;&gt;&lt;img align=&quot;right&quot; src=&quot;assets/brand/coffee-icon.svg&quot; width=&quot;104&quot; height=&quot;104&quot; alt=&quot;Coffee brand assets&quot;&gt;&lt;/a&gt;

# Coffee

**A self-hosted, zero-LLVM language with a 500 KB embeddable native JIT.**

[Download v0.10.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.1) · [Language guide](GUIDE.md) · [Documentation](https://www.google.com/search?q=docs%2FREADME.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](https://www.google.com/search?q=LICENSE) · [](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee pairs Python-like indentation syntax with compile-time ownership checks and deterministic cleanup—**no tracing GC, no LLVM, and no Rust or C compiler required to bootstrap on Linux**. Ship a standalone native executable, or embed [cfjit](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h) into C, Rust, Python, or JS hosts to compile and hot-swap `.cflib` plugins at runtime.

- **4.03 MB full self-hosted toolchain** (`coffee2` 2.17 MB, `cflsp` 792 KB, `tea` 580 KB, `cfjit` 500 KB, `cfprof` 34 KB) with a ~15s 3-stage fixed-point bootstrap.
- **Sub-millisecond cold JIT startup** (0.63 ms median—14x faster than Python 3.11, 185x faster than Node.js v18 / V8) with `.cim` native image caching.
- **Near `gcc -O2` native throughput** across compute loops, with non-blocking generational hot reload (`cfjit_owner_replace`), automatic concurrency analysis, cross-platform worker isolation, and a verified Linux machine-code sandbox (`--sandbox`).

## Performance and footprint

Measured on Intel Xeon 6985P-C (Linux x86-64, 5-run median wall time, all outputs and exit codes verified 100% identical against GCC 12.2 `-O2 -march=x86-64` and Node.js v18.20 / V8). Naive recursion (`fib(38)`) is included for transparency—GCC converts one recursive branch into a loop (51 ms vs 126 ms in `cfjit`, 403 ms in V8). See [performance history](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md) and [JIT design](https://www.google.com/search?q=docs%2Fexplanation%2Fjit-design.md).





&lt;a id=&quot;第一个程序&quot;&gt;&lt;/a&gt;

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

Download the archive and its matching `.sha256` file from [Releases](https://github.com/nostalgiatan/coffee/releases/latest), verify the [digest](https://www.google.com/search?q=GUIDE.md%23download-and-verify), and extract the archive. Place `job.cf` in the extracted directory and run:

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

Use `tea help check` for options. [VS Code commands](https://www.google.com/search?q=editors%2Fvscode%2FREADME.md) run project tasks in a trusted workspace. For live diagnostics, point your [LSP client](https://www.google.com/search?q=coffee%2Flsp%2FREADME.md) at `tea lsp`.

### What to try on master

The [sensor preview](https://www.google.com/search?q=library%2Fstd%2Fexamples%2Fsensor_preview.cf) reads a JSON batch, rejects out-of-range `u16` samples, and caps a `clone` of the buffer while keeping the original available. Its generic byte counter uses `sizeof(T)`:

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

Use [match inside an expression](https://www.google.com/search?q=SYNTAX.md%23match-%E8%AF%AD%E5%8F%A5), for example `scale(match ready: (True -> 10, False -> 0))`. An [async task](https://www.google.com/search?q=docs%2Freference%2Fasync.md) can keep an owned class or a nested buffer across a wait; if cancelled, Coffee releases the value saved at its last suspension.

## How Coffee differs

| If you use… | What changes in Coffee |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | Keep indentation, `def`, and simple assignments. Coffee checks types before execution and emits native code—a standalone program needs no Python installation. |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Passing a Rust `String` by value moves it. An ordinary Coffee resource parameter borrows by default; declare `take` to receive ownership. Explicit `&T` and `&mut T` remain available. |
| C | Keep a [C interface](https://www.google.com/search?q=docs%2Fhow-to%2Flink-a-c-library.md) for existing libraries. `with` and `__drop__` release owned resources on early returns, and the compiler checks [typed errors](https://www.google.com/search?q=GUIDE.md%23typed-errors) propagated with `?`. |

## Embeddable plugins with `cfjit`

`cfjit` loads `.cflib` IR modules directly into memory using the compiler's own optimizing backend and exposes a compact C ABI ([cfjit.h](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h)) with in-tree bindings for **C, Rust, Python, and JS/TS** (`coffee/jit/bindings/`):

- **Non-blocking hot reload:** Managed contexts (`cfjit_owner_new` / `cfjit_owner_replace`) publish updated modules without stalling in-flight calls and reclaim retired mappings once their last reader returns.
- **Automatic concurrency:** Pure/stateless exports and reentrant host callbacks (`cfjit_register_parallel`) run concurrently across threads; stateful plugins automatically execute exclusively.
- **Isolation & sandboxing:** Linux and Windows x86-64 DLLs support isolated worker processes (`CFJIT_WORKER`) with timeouts. On Linux, `cfjit` also provides W^X page separation and a verified linear-memory machine-code sandbox (`CFJIT_SANDBOX`).

## Choose a starting point

Use the [v0.10.1 source tree](https://github.com/nostalgiatan/coffee/tree/v0.10.1) for examples and tests outside the download archives.

| Goal | Example and tools |
|---|---|
| Build a command-line tool | [cfquery](https://www.google.com/search?q=apps%2Fcfquery%2FREADME.md) filters JSONL one record at a time. [Tea](https://www.google.com/search?q=docs%2Freference%2Ftea.md) builds, tests, and bundles projects for offline use. |
| Serve local HTTP requests | [cfserver](https://www.google.com/search?q=apps%2Fcfserver%2FREADME.md) multiplexes 32 connections on one thread with nonblocking IPv4 TCP (loopback, without TLS). |
| Distribute a library | Publish [one .cflib](https://www.google.com/search?q=docs%2Farchitecture%2Fcflib.md). The compiler links selected functions into Linux, Windows, and macOS programs and checks [class layouts and ownership transfers](https://www.google.com/search?q=docs%2Farchitecture%2Fcflib.md%23transfer-a-class-without-shipping-its-source) without source. On Linux, [Tea can publish a shared library and declarations](https://www.google.com/search?q=coffee%2Ftea%2FREADME.md%23build-a-linux-shared-library). |
| Schedule async work | [Suspend inside a loop](https://www.google.com/search?q=docs%2Freference%2Fasync.md%23suspend-inside-a-loop) and retain strings, [generic resources](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_generic_owner.cf), or [a borrow of a dynamically indexed element](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_index.cf). [A with block](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_with.cf) cleans up on cancellation. [Task groups](https://www.google.com/search?q=docs%2Freference%2Fasync.md%23parent-owned-task-groups) wait for or cancel a subtree on one thread. |
| Connect to a service | Use [TCP](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_tcp_ipv6_scope.cf) and [UDP](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_udp_ipv6.cf) over IPv4 and IPv6 on Linux, Windows, and macOS. Resolve [A and AAAA records](https://www.google.com/search?q=library%2Fstd%2Fsrc%2Fdns.cf) or use the [HTTP client and WebSocket server](https://www.google.com/search?q=library%2Fstd%2FREADME.md%23tcp-and-http). [HTTPS](https://www.google.com/search?q=library%2Ftls%2FREADME.md) is an optional Linux package using OpenSSL 3. |
| Change a rule while serving requests | [cfrules](https://www.google.com/search?q=apps%2Fcfrules%2FREADME.md) tests a replacement JIT module on Linux and keeps the previous rule if loading fails. |
| Edit a multi-file project | [cflsp](https://www.google.com/search?q=coffee%2Flsp%2FREADME.md) checks incremental edits, completes typed members, and finds or renames symbols across workspace folders on Linux, macOS, and Windows. [Tea](https://www.google.com/search?q=docs%2Freference%2Ftea.md%23switch-local-dependencies-with-tea-update) updates local dependencies, with [interrupted update recovery](https://www.google.com/search?q=docs%2Freference%2Ftea.md%23tea-recover) on Windows. |
| Add scripting to a host | [cfjit](https://www.google.com/search?q=GUIDE.md%23embedding-cfjit) runs compiled modules in process or in a worker. Start with the [C API](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h) or the [Windows SDK](https://www.google.com/search?q=coffee%2Fplatform%2Fwindows%2FREADME.md). |
| Embed a computation | [Export a WebAssembly function or a native object](https://www.google.com/search?q=docs%2Freference%2Fportable-targets.md) for macOS, Windows ARM64, FreeBSD, or a host without an OS. |
| Explore the compiler | Follow [the compilation pipeline](https://www.google.com/search?q=docs%2Freference%2Fpipeline.md), inspect [machine code](https://www.google.com/search?q=docs%2Fhow-to%2Femit-machine-code.md), or [run a test](https://www.google.com/search?q=docs%2Fhow-to%2Frun-the-tests.md). |

Use [when](https://www.google.com/search?q=SYNTAX.md%23compile-time-selection) to select imports before type checking. On Linux, `cfjit --print-target` shows the detected JIT architecture, and [Tea](https://www.google.com/search?q=docs%2Freference%2Ftea.md%23tea-jit) can run cross-target projects under QEMU with `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64`.

## Current limits

Package dependencies are local. Windows and macOS can [relink closed applications from modules](https://www.google.com/search?q=docs%2Farchitecture%2Fmodular-bootstrap.md%23windows-pe-and-macos-mach-o). ELF layout replay and the JIT machine-code sandbox require Linux. Windows x64 and ARM64 can link EXEs and [single-object DLLs](https://www.google.com/search?q=coffee%2Fld%2Ftests%2Fpe-shared.md) directly; the macOS linker handles writable globals and [49 libSystem calls](https://www.google.com/search?q=coffee%2Fld%2Ftests%2Fmach-imports.md) without the SDK. See the [platform details](https://www.google.com/search?q=GUIDE.md%23current-limitations).

### Limits in the 0.12.2 release candidate

| Area | What to expect |
|---|---|
| [Module compilation](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.md) | Each IR unit owns its symbols and types. Units still share read-only syntax and address facts. Global initializers run in source order. |
| [Borrow checking](https://www.google.com/search?q=docs%2Freference%2Fcli.md) | Linux incremental builds can use `-j` for concurrent ownership checks. Resident sessions and native Windows and macOS builds check these ranges serially. |
| [References across await](https://www.google.com/search?q=docs%2Freference%2Fasync.md) | Dynamic indices are evaluated once. A call may return a live reference across a wait only when the compiler can reconstruct one path to a saved owner. |
| [DNS](https://www.google.com/search?q=library%2Fstd%2FREADME.md%23tcp-and-http) | A and AAAA lookups use UDP and share a deadline across aliases. Truncated replies fail; there is no TCP retry or built-in DNS cache. |

## Evidence you can reproduce

- **Byte-identical modular bootstrap:** [Modular bootstrap](https://www.google.com/search?q=docs%2Farchitecture%2Fmodular-bootstrap.md) rebuilds the compiler from 175 CFL2 libraries and one manifest (also verified on AArch64 and RV64 under QEMU). The [full Linux x86-64 compiler](https://www.google.com/search?q=docs%2Freference%2Fprofiles.md) is **2,278,896 bytes** (native-only: **1,931,176 bytes**). Use `coffee/driver/tools/build-from-seed.sh DIR --modules-only` for local compiler edits.
- **Fast incremental sessions:** In [30 paired runs](https://www.google.com/search?q=docs%2Farchitecture%2Fperformance-paths.md%23local-work), a one-line edit to the compiler entry took **75.0 ms** median (**82.9 ms** p95) in a [Linux build session](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.md) vs **112.0 ms** in a fresh process, producing byte-identical outputs. Independent [lexer/parser edits](https://www.google.com/search?q=coffee%2Fdriver%2Ftools%2Fcheck-component-edits.md) compiled **1 unit and reused 178**.
- **Compact IR decoding:** In the [CFL2 benchmark](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md%23current-toolchain), 256 exports packed into **56,787 bytes** with **1.118 ms** median decoding.
- **Load-verified CI:** An [extended CI run](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) verified **4,096 HTTP responses** on each of Linux x86-64, Linux ARM64, and Windows x86-64, plus **one million JIT calls** on Linux x86-64.
- **Structured tooling:** Diagnostics report expected/actual types and first move sites (`coffee2 --diagnostics=json`, [tea test --json](https://www.google.com/search?q=docs%2Freference%2Ftea.md%23machine-readable-tests), [--dev-link](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.md%23development-linking)). See the [optimizer study](https://www.google.com/search?q=docs%2Farchitecture%2Foptimizer.md) and [bootstrap reproduction guide](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md%23reproduce-the-bootstrap).

[Syntax](SYNTAX.md) · [Standard library](https://www.google.com/search?q=library%2Fstd%2FREADME.md) · [Editor setup](https://www.google.com/search?q=coffee%2Flsp%2FREADME.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](https://www.google.com/search?q=NOTICE)
