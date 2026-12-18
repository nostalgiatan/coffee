<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee brand assets"></a>

# Coffee

**A statically typed language for native tools and embeddable plugins.**

[Download v0.10.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.1) · [Language guide](GUIDE.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee pairs indentation-based syntax with compile-time ownership checks.
A function signature tells you whether a call reads, modifies or takes a
resource. The compiler inserts cleanup on return and on recoverable errors.
You can ship a native executable or compile a module at runtime inside a host.

<a id="第一个程序"></a>

## One job, three ways to pass it

Save this as `job.cf`. The same job passes through three functions.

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

Try adding `show(job)` after `run(job)`. The compiler flags the transfer
with **E302** because a later read still needs the value.

## Run it

Download the archive and its matching `.sha256` file from
[Releases](https://github.com/nostalgiatan/coffee/releases/latest). Check the
[digest](GUIDE.md#download-and-verify) and extract the whole archive.
Place `job.cf` in the extracted directory and run the commands there.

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

Both programs print

```text
queued draft
running index
```

### Try the 0.12.2 release candidate

The commands above work with v0.10.1. In a packaged **0.12.2** Linux
build, put the extracted `bin` on `PATH` and keep `library` beside `bin`.
You can then compile `job.cf` from any directory with `coffee2 job.cf -o job`.
To start a project, run these commands in an empty directory.

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

Use `tea help check` for options. [VS Code commands](editors/vscode/README.md)
run project tasks in a trusted workspace. For live diagnostics, point your
[LSP client](coffee/lsp/README.md) at `tea lsp`.

### What to try on master

The [sensor preview](library/std/examples/sensor_preview.cf) reads a JSON batch,
rejects out-of-range `u16` samples and caps a `clone` of the buffer. The original
remains available. Its generic byte counter uses `sizeof(T)`. In a checkout with
the 0.12.2 tools on `PATH`, run the following commands.

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

Use [`match` inside an expression](SYNTAX.md#match-语句), for example
`scale(match ready: (True -> 10, False -> 0))`. An [async task](docs/reference/async.md)
can keep an owned class or a nested buffer across a wait. If the task
is cancelled, Coffee releases the value saved at its last suspension.

## How Coffee differs

| If you use… | What changes in Coffee |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | Keep indentation, `def` and simple assignments. Coffee checks types before execution and emits native code. A standalone program needs no Python installation. |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Passing a Rust `String` by value moves it. An ordinary Coffee resource parameter borrows by default. Declare `take` to receive ownership. Explicit `&T` and `&mut T` remain available. |
| C | Keep a [C interface](docs/how-to/link-a-c-library.md) for existing libraries. In Coffee, `with` and `__drop__` release owned resources on early returns. The compiler checks [typed errors](GUIDE.md#typed-errors) propagated with `?`. |

Coffee uses deterministic cleanup without a tracing garbage collector.
Its [self-hosted compiler](coffee/driver/README.md) generates machine code
directly. The Linux bootstrap needs neither Rust nor LLVM.

## Choose a starting point

Use the [v0.10.1 source tree](https://github.com/nostalgiatan/coffee/tree/v0.10.1) for examples and tests that are outside the download archives.

| Goal | Example and tools |
|---|---|
| Build a command-line tool | [cfquery](apps/cfquery/README.md) filters JSONL one record at a time. [Tea](docs/reference/tea.md) builds, tests and bundles projects for offline use. |
| Serve local HTTP requests | [cfserver](apps/cfserver/README.md) multiplexes 32 connections on one thread with nonblocking IPv4 TCP. It serves up to 100 ordered requests per connection on loopback, without TLS. |
| Distribute a library | Publish [one `.cflib`](docs/architecture/cflib.md). The compiler links selected functions into Linux, Windows and macOS programs and checks [class layouts and ownership transfers](docs/architecture/cflib.md#transfer-a-class-without-shipping-its-source) without the producer source. On Linux, [Tea can publish a shared library and its declarations](coffee/tea/README.md#build-a-linux-shared-library). |
| Schedule work | [Suspend inside a loop](docs/reference/async.md#suspend-inside-a-loop) and retain strings, [generic resources](library/std/tests/test_async_generic_owner.cf) or [a borrow of a dynamically indexed element](library/std/tests/test_async_index.cf). [A `with` block](library/std/tests/test_async_with.cf) cleans up on cancellation. A [static client](docs/reference/async.md#keeping-an-imported-owner-alive) can retain an imported owner across `await`. [Task groups](docs/reference/async.md#parent-owned-task-groups) wait for or cancel a subtree on one thread. |
| Connect to a service | Use [TCP](library/std/tests/test_tcp_ipv6_scope.cf) and [UDP](library/std/tests/test_udp_ipv6.cf) over IPv4 and IPv6 on Linux, Windows and macOS. Resolve [A and AAAA records](library/std/src/dns.cf) or use the [HTTP client and WebSocket server](library/std/README.md#tcp-and-http). [HTTPS](library/tls/README.md) is an optional Linux package using OpenSSL 3. |
| Change a rule while serving requests | [cfrules](apps/cfrules/README.md) tests a replacement JIT module on Linux and keeps the previous rule if loading fails. |
| Edit a multi-file project | [cflsp](coffee/lsp/README.md) checks incremental edits, completes typed members and finds or renames module symbols across workspace folders on Linux, macOS and Windows. [Tea](docs/reference/tea.md#switch-local-dependencies-with-tea-update) updates local dependencies. Windows also supports [interrupted update recovery](docs/reference/tea.md#tea-recover). |
| Add scripting to a host | [cfjit](GUIDE.md#embedding-cfjit) runs compiled modules in process or in a worker. On Linux, managed contexts can replace a module while earlier calls finish. Start with the [C API](coffee/jit/include/cfjit.h) or the [Windows SDK](coffee/platform/windows/README.md). |
| Embed a computation | [Export a WebAssembly function or a native object](docs/reference/portable-targets.md) for macOS, Windows ARM64, FreeBSD or a host without an OS. |
| Explore the compiler | Follow [the compilation pipeline](docs/reference/pipeline.md), inspect [machine code](docs/how-to/emit-machine-code.md) or [run a test](docs/how-to/run-the-tests.md). |

Use [`when`](SYNTAX.md#compile-time-selection) to select imports before
type checking. [Tea](docs/reference/tea.md#select-dependencies-and-features)
and the editor share the selected target and features.

On Linux, `cfjit --print-target` shows which CPU the JIT will generate code
for. [Tea](docs/reference/tea.md#tea-jit) can build and run the same project
under QEMU with `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64`.
It reads the guest executable before compiling.

**Current limits.** Package dependencies are local. Windows and macOS can [relink closed applications from modules](docs/architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o). ELF layout replay and the JIT sandbox require Linux. The Windows preview supports selected
system imports. Windows x64 and ARM64 can link EXEs and [single-object DLLs](coffee/ld/tests/pe-shared.md) directly. The macOS linker handles writable globals and [49 libSystem calls](coffee/ld/tests/mach-imports.md) without the SDK. See the [platform details](GUIDE.md#current-limitations).

### Limits in the 0.12.2 release candidate

| Area | What to expect |
|---|---|
| [Module compilation](docs/architecture/compilation-sessions.md) | Each IR unit owns its symbols and types. Units still share read-only syntax and address facts. Global initializers run in source order. |
| [Borrow checking](docs/reference/cli.md) | Linux incremental builds can use `-j` for concurrent ownership checks. Resident sessions and native Windows and macOS builds check these ranges serially. |
| [References across `await`](docs/reference/async.md) | Dynamic indices are evaluated once. A call may return a live reference across a wait only when the compiler can reconstruct one path to a saved owner. If it cannot, end the borrow before waiting. |
| [DNS](library/std/README.md#tcp-and-http) | A and AAAA lookups use UDP and share a deadline across aliases. Truncated replies fail. There is no TCP retry or built-in DNS cache. |

## Evidence you can reproduce

[Modular bootstrap](docs/architecture/modular-bootstrap.md) rebuilds the
compiler from a manifest and CFL2 libraries alone. The next generation must
match byte for byte and reproduce the ordinary whole-program compiler.

The [CFL2 benchmark](docs/explanation/performance.md#current-toolchain) packs 256
exports into **56,787 bytes**. Median decoding took **1.118 ms** on the
test machine. A static link can decode just the functions it needs.

The [full Linux x86-64 compiler](docs/reference/profiles.md) is **2,278,896 bytes**.
The native-only build is **1,931,176 bytes**. Both reproduced themselves byte
for byte. The seed now builds the first compiler from **175 libraries**
and one manifest. Use `coffee/driver/tools/build-from-seed.sh DIR --modules-only` for local compiler edits. An earlier [source-free link](docs/architecture/modular-bootstrap.md)
also ran on AArch64 and RV64 under QEMU.

A [Linux build session](docs/architecture/compilation-sessions.md) keeps
verified import trees across edits. In [30 paired runs](docs/architecture/performance-paths.md#local-work)
a one-line change to the compiler entry took **75.0 ms** median
(**82.9 ms** p95) in a session and **112.0 ms** in a fresh process.
Both paths verified and published byte-identical executables.

After the initial joint check we also rebuilt the [lexer and parser independently](coffee/driver/tools/check-component-edits.md).
With seven other packages offline each edit compiled **one unit and reused 178**.
Both compilers matched clean builds byte for byte. Splitting limits inlining across units.
Editing an imported file can take longer.

The [diagnostic guide](docs/reference/cli.md#source-diagnostics) shows the
expected type, the actual type and the first move when known. Linux editors
can use `coffee2 --diagnostics=json`. [`tea test --json`](docs/reference/tea.md#machine-readable-tests)
reports one result per file on Linux, macOS and Windows.
[Development linking](docs/architecture/compilation-sessions.md#development-linking)
keeps compatible code addresses stable across edits.
The [optimizer study](docs/architecture/optimizer.md) explains when a
control-flow analysis can survive a rewrite. [Run the checks](docs/explanation/performance.md#reproduce-the-bootstrap).

An [extended CI run](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) verified 4,096
HTTP responses on **each** of Linux x86-64, Linux ARM64 and Windows x86-64.
The Linux x86-64 embedding test also checked one million JIT calls.
These are correctness checks under load. Timings depend on the runner.

[Syntax](SYNTAX.md) · [Standard library](library/std/README.md) · [Editor setup](coffee/lsp/README.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](NOTICE)
