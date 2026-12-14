# Coffee

**A statically typed language for native tools and embeddable plugins.**

[Download v0.10.0](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.0) · [Language guide](GUIDE.md) · [Documentation](docs/README.md) · [简体中文](README.zh-CN.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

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

These capabilities describe `master`. Build from source for persistent HTTP,
cached editor analysis and Windows dependency updates added after v0.10.0.

| Goal | Example and tools |
|---|---|
| Build a command-line tool | [cfquery](apps/cfquery/README.md) filters JSONL one record at a time. [Tea](docs/reference/tea.md) builds, tests and bundles projects for offline use. |
| Serve local HTTP requests | [cfserver](apps/cfserver/README.md) multiplexes 32 connections on one thread with nonblocking IPv4 TCP. It serves up to 100 ordered requests per connection on loopback, without TLS. |
| Edit a multi-file project | [cflsp](coffee/lsp/README.md) checks unsaved imports, reuses diagnostics and completes typed members. [Tea](docs/reference/tea.md#switch-local-dependencies-with-tea-update) updates local dependencies on Linux and Windows. |
| Add scripting to a host | [cfjit](GUIDE.md#embedding-cfjit) runs compiled modules in process or in a worker. Start with the [C API](coffee/jit/include/cfjit.h) or the [Windows SDK](coffee/platform/windows/README.md). |
| Explore the compiler | Follow [the compilation pipeline](docs/reference/pipeline.md), inspect [machine code](docs/how-to/emit-machine-code.md) or [run a test](docs/how-to/run-the-tests.md). |

**Current limits.** Package dependencies are local. Incremental builds and
the JIT sandbox are Linux-only. The Windows preview supports selected
system imports. macOS is unsupported. See the [platform details](GUIDE.md#current-limitations).

## Evidence you can reproduce

The current static Linux x86-64 compiler is **1,553,328 bytes**.
[Four paired builds](docs/explanation/performance.md#front-end-and-ir-cleanup--2026-12-14) of the same sources took a median of 1.365 s, down from 1.465 s.
A single edit remained at 190 ms.
Two self-compilation generations matched the seed byte for byte.
[Reproduce the measurements](docs/explanation/performance.md#reproduce-the-bootstrap)
to compare full builds, cache hits and edits on your machine.

An [extended CI run](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) verified 4,096
HTTP responses on **each** of Linux x86-64, Linux ARM64 and Windows x86-64.
The Linux x86-64 embedding test also checked one million JIT calls.
These are correctness checks under load. Timings depend on the runner.

[Syntax](SYNTAX.md) · [Standard library](library/std/README.md) · [Editor setup](coffee/lsp/README.md) · [Contributing](CONTRIBUTING.md) · [Send feedback](https://github.com/nostalgiatan/coffee/issues/new/choose) · [Notices](NOTICE)
