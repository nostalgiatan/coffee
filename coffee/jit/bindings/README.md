# Embedding Coffee

On Linux, the [C header](../include/cfjit.h), [Rust crate](rust/README.md)
and [Python module](python/README.md) all use the same POSIX library.
You can bootstrap the compiler without building any bindings.

The full Linux library and Windows x64 DLL provide `cfjit_run`. The
[portable objects](../../../docs/reference/portable-targets.md) for macOS
and Windows ARM64 expose `cfjit_portable_run` with a different signature.
Use in-process APIs on these targets. Bindings check for the worker
before starting a child. They never reinterpret a portable entry point
as a full worker.

## Extracted SDKs

Linux x86-64 and AArch64, both Mac architectures and Windows x64 ship
[JS/TS](js/README.md), Python and Rust sources under `bindings`. From the
repository root run `python3 -B coffee/driver/tests/sdk/javascript.py SDK_ROOT`
to compare the packaged JS files with this checkout. With Node.js installed,
the test also checks capability selection with a simulated FFI and uses
Cargo offline to build the packaged Rust broker. A Node client then loads a
real module and checks calls over loopback. Use `--files-only` on packaging
hosts without runtime tools.

## Prepare a local application

Start at the repository root with `coffee2` and `cfjit` built from the same
checkout. The packaging script needs a C compiler, `ar` and `objcopy`.

```sh
bin="$PWD/target/coffee-seed"
export CFJIT_LIB_DIR="$bin/jit" CFJIT_BIN="$bin/cfjit"
coffee/jit/tools/build-lib.sh "$bin/coffee2" "$CFJIT_LIB_DIR"
"$bin/coffee2" coffee/jit/tests/isolated/sample.cf -j 1 --emit-lib=runtime -o sample.cflib
```

Rust links the static archive at build time. Python loads the shared library
at import time. Keep the matching executable available for process calls.
The examples use `sample.cflib`. Its global state and void exports require
`--emit-lib=runtime`. The loader also accepts portable libraries
built with `--emit-lib` and selects the kind from the CFL2 header.

| Operation | C | Rust | Python |
|---|---|---|---|
| Trusted source | `cfjit_load_source` | `load_source` with the `source` feature | `load_source` if `has_source()` |
| Reusable indexed input | `cfjit_prepare`, `cfjit_load_prepared`, `cfjit_prepared_release` | `Prepared` with the `prepared` feature | `Prepared` if `has_prepared()` |
| Fresh process | `cfjit_run` | `run_i64`, `run_void` | `run_i64`, `run_void` |
| Native mode | `CFJIT_WORKER` | `Mode::Worker` | `mode="worker"` |
| Checked sandbox | `CFJIT_SANDBOX` | `Mode::Sandbox { heap_mb: 8 }` | `mode="sandbox", heap_mb=8` |
| Persistent context | `cfjit_new`, `cfjit_close` | `Context::new()`, `close`, `Drop` | `with Context() as ctx` |
| Capabilities | `cfjit_caps` | `caps()` | `caps()` |
| Managed context | `cfjit_owner_new` | `Context::owner_new()` | `with Context.owner_new() as ctx` |
| Publish and poll for reclamation | `cfjit_owner_replace`, `cfjit_owner_drain` | `owner_replace`, `owner_drain` | `owner_replace`, `owner_drain` |
| Trusted calls | `cfjit_call_i64v`, `cfjit_call_void` | `call_i64`, `call_void` | `call_i64`, `call_void` |
| Pure integer batch | `cfjit_map_i64` | `map_i64` | `map_i64` |

Use a fresh process when a plugin failure must leave the host alive. The
sandbox also restricts guest memory and denies guest standard I/O and host
imports. Its heap setting does not bound the memory used for compilation.
Set a timeout and apply external OS isolation for hostile inputs.

Use a persistent context only with trusted code. After `replace`, unload
the old handle yourself. For automatic reclamation, start with
`owner_new` and use `owner_replace`. The library frees the old mapping
when its last checked call returns, or immediately if idle. No module
address may escape a managed call, even as an integer. Plugins
executing in the host can terminate it. Rust and Python can [register host callbacks](#bidirectional-host-callbacks-tiered-by-runtime).
Neither wrapper exposes raw module addresses or fork-based calls. See [execution modes and limits](../README.md#choose-an-execution-mode).

## Run the integration tests

With a current `coffee2` and `tea` on PATH, run these commands from the
repository root. The first command builds and checks the C host. The second
uses that exact test directory for both higher-level bindings.

```sh
(cd coffee/jit && tea test -j 1 tests/test_embed.cf)
coffee/jit/tools/test-bindings.sh
```

The optional second step needs Python 3 and a Rust 2024 toolchain with
`std::io::pipe`. Keep `coffee2` on PATH. Both suites compile the
[managed call fixture](tests/owner.cf) with `-j 1` and use anonymous pipes
to hold an old call across publication. Cargo
runs offline with a temporary debug target under the JIT project. The
fixtures include the [sample](../tests/isolated/sample.cf), the
[stateful plugin](../tests/isolated/plugin.cf) and an import that the
sandbox must reject. Rebuild the C fixture after changing the JIT.

## Local broker latency

Keep a client connected to `cfjit-host` for repeated calls. On Linux and
macOS the socket listener waits for a connection or shutdown without a
periodic timer. The shutdown handler finishes the acknowledgement attempt
before waking the listener. Plain JSON strings borrow the incoming UTF-8
frame until the request ends. Escapes are decoded into owned strings.
The four-byte length prefix and JSON wire format stay the same.

Measure connection plus first reply, module loading and calls on an
existing connection separately. The [library benchmark](../README.md#measuring-startup-and-dispatch-on-linux)
measures the native path without the broker. Run
[test_host_integration.py](test_host_integration.py) with `CFJIT_HOST_BIN`
set to the broker executable and `CFJIT_WORKER_PLUGIN` set to the compiled
[callback fixture](../tests/win64/first.cf) to check both loopback TCP and
Unix sockets on Linux.

## Bidirectional host callbacks (tiered by runtime)

| Binding | `register` | `register_parallel` | Lifetime / safety |
| --- | --- | --- | --- |
| C / C++ | Native | Native | Caller keeps function pointer alive |
| Rust | `unsafe fn register` | `unsafe fn register_parallel` | Pass a `*mut c_void` pointing to an `extern "C" fn` with the exact signature. Keep it live until close. Never unwind across FFI. |
| Python | `ctx.register(name, fn, arity=1)` | Intentionally omitted (GIL) | `ctypes.CFUNCTYPE` retained until `close()` succeeds |
| JS / TS | `ctx.register(name, fn, arity = 1)` | Intentionally omitted (single-threaded) | Bun `JSCallback` / Deno `UnsafeCallback` / Node `koffi` retained until `close()` succeeds |

Sandboxed worker runs (`CFJIT_SANDBOX`) reject modules with imports. On Windows non-sandboxed `call_*_isolated`, callback RPC supports up to 32 callbacks and 8 `int64_t` arguments per callback.
