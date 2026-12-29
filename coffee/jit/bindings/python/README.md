# Coffee JIT for Python

On Linux, use Python 3.8+ with the POSIX [C ABI](../../include/cfjit.h).
Copy `cfjit.py` onto your Python path. Before importing it, point
`CFJIT_LIB_DIR` at the directory containing `libcfjit.so`. Use a matching
`cfjit` executable. The binding uses only the Python standard library.
Bootstrapping Coffee does not require Python.

The macOS SDK supports in-process calls through `Context`. It does not advertise worker or sandbox execution, so fresh-process helpers raise `NotImplementedError`. Use the full Linux library or Windows x64 DLL for those helpers.

## Connect to a local broker

SDKs built from this checkout include `cfjit_client.py` alongside `cfjit.py`.
Add `bindings/python` to `PYTHONPATH` and use the port printed by a trusted
local `cfjit-host --tcp 127.0.0.1:0`. The client uses only the Python standard
library and needs no `CFJIT_LIB_DIR`. It shares the broker's loaded modules
with other clients. Closing a connection leaves the broker running.

```python
import sys
from cfjit_client import CfjitClient

with CfjitClient(tcp=("127.0.0.1", int(sys.argv[1]))) as client:
    print(client.ping(), client.list_modules())
```

## Loading a trusted source unit

Check the library you loaded. `has_source()` requires both the capability
and the entry point. A 0.13.1 release library still accepts CFLIB input.
The new threaded builds also accept a single self-contained source unit,
without imports, embedded NUL bytes or filesystem access during loading.
Pass a string or 1 to 1,048,576 bytes. Compiled code runs with host privileges.
Never use this path as a fallback from a sandbox or worker.

```python
import cfjit

if cfjit.has_source():
    with cfjit.Context.owner_new() as ctx:
        ctx.load_source("c def twice(x: int) -> int: return x * 2\n")
        assert ctx.call_i64("twice", 21) == 42
```

Use the threaded library for this example. A serial Win64 build has
`Context()` only. Serialize every call across the DLL, including closes,
and keep callbacks from reentering it. Unsupported optional in-process
methods raise `JitError` with code `-8`.

For a trusted, eligible indexed runtime CFLIB, `has_prepared()` checks
the whole prepare/load/release interface. Each managed context owns an
independent instance. Closing the preparation prevents new loads and
keeps existing instances valid.

```python
with cfjit.Context.owner_new() as a, cfjit.Context.owner_new() as b:
    with cfjit.Prepared(data) as image:
        a.load_prepared(image)
        b.load_prepared(image)
    assert a.call_i64("twice", 21) == b.call_i64("twice", 21)
```

Here `data` must contain an indexed runtime module with at least ten
eligible exports, including `twice`.

## Fresh processes

Choose the mode explicitly. Use `mode="sandbox"` for restricted execution and set
a timeout. Apply OS permission and resource limits to hostile inputs. The sandbox rejects imports. Linux verifies generated code and disables
standard streams. Windows uses a Job Object. A native `"worker"` inherits host permissions and can use
standard streams. Neither mode falls back to the other or executes the module in Python.

```python
from pathlib import Path
import cfjit

data = Path("sample.cflib").read_bytes()
result = cfjit.run_i64(data, "two", 40, 2, mode="sandbox",
                       timeout_ms=2000, heap_mb=64)
cfjit.run_void(data, "clear", mode="worker", timeout_ms=2000)
```

Each call starts a new process through `cfjit_run`. Supply the executable path
in `CFJIT_BIN` or with `exe=`. Keep SIGCHLD waitable and let the library reap
its children. `timeout_ms` accepts 0 (unlimited, the default) through 2147483647.
`heap_mb` defaults to 0 and must stay 0 for workers. In the Linux sandbox, set it
to 1 through 4096 MiB to cap the allocator at the lower of that value and
the image limit. Process RSS can exceed this cap. On Windows, a positive sandbox limit applies to process memory.

## Trusted in-process calls

Only load trusted libraries into a `Context`. Signature checks cannot prevent
plugin crashes or exits from terminating Python.

```python
with cfjit.Context() as ctx:
    old = ctx.load(data)
    assert ctx.call_i64("zero") == -9000000001
    ctx.call_void("clear")
    assert ctx.map_i64("transform", [0, 1], workers=2) == [28, 36]
    new = ctx.replace(old, data)
    ctx.unload(old)
    ctx.unload(new)
```

Module handles belong to their context. `replace` retires the old handle until unload or close.
`ctx.swap(old, data)` reclaims the old mapping before returning a new handle.
Stop using addresses from the module first. An active context reports −6.
Failure leaves the old module usable.
`map_i64` requires a pure unary export, nonempty input and 1 to 16 workers.

Threads may share a context. The library admits concurrent stateless calls
and reports conflicting access as busy. Join callers before leaving `with`.
`close()` is idempotent after success. Retry a busy close after calls finish.
Garbage collection provides best-effort cleanup during normal execution only.

## Managed replacement

Use a managed context when a checked call may still be running at replacement
time. Trust both generations, preserve imported ABIs and allow for overlapping
execution. No module address may escape the call, even as an integer.

```python
with cfjit.Context.owner_new() as ctx:
    old = ctx.load(data)
    current = ctx.owner_replace(old, data)
    ctx.owner_drain()
    assert ctx.call_i64("two", 40, 2) == 42
    ctx.unload(current)
```

Successful `owner_replace` publishes a fresh handle. Leave the old handle
to the library. The mapping is released immediately if idle or on the last
checked return. Failure preserves the original bindings. Publication can
overlap shared and exclusive calls. An exclusive call keeps its original
entry and transitive imports across repeated replacements. Other calls
remain blocked until it returns, then use the latest published bindings.

`owner_drain()` polls once and raises `JitError` with code -6 during
publication or while retired calls remain. Retry later. A return of `None`
can coexist with live calls and modules retained by ordinary `replace`.
Join callers before leaving the context manager. Both owner operations
report -1 for an ordinary or closed context.

## Results and errors

Pass the `.cflib` contents as `bytes`, a nonempty UTF-8 name as `str` without NUL, and 0 to 8 signed
64-bit integers. Void calls return `None`. Negative integer results are data.
Python rejects invalid types and ranges with `TypeError` or `ValueError`.

`JitError` carries `operation`, `code` and `diagnostic`. Codes depend on the
operation. For example, close reports busy as -6 and unload reports busy or
still imported as -2. Context creation reports 0 on exhaustion. Process
errors include -2 for entry mismatch, -3 for load failure, -4 for exit,
-5 for signal or trap, -6 for launch or system failure, -7 for timeout
and -8 for sandbox rejection.

## Standalone integration tests

Run the [shared host tests](../README.md#run-the-integration-tests) first to prepare
the library, worker and `.cflib` fixtures. For Python only, start at the repository root.

```sh
fixture="$PWD/coffee/jit/target/test/test_embed"
export CFJIT_LIB_DIR="$fixture/lib" CFJIT_BIN="$fixture/cfjit"
export CFJIT_PLUGIN="$fixture/plugin.cflib" CFJIT_SAMPLE="$fixture/sample.cflib"
export CFJIT_IMPORT="$fixture/ema1.cflib"
python3 -B coffee/jit/bindings/python/test_cfjit.py -v
```

Run in a dedicated process. The suite checks context capacity, file
descriptors and child cleanup. Append `Trusted Validation` to run without
launching the CLI. The managed tests use `coffee2` on PATH to compile a
fixture that waits on an anonymous pipe across replacement. Select them
with `Trusted.test_owner_replace Trusted.test_owner_drain_across_publication`.
