# cfjit for Rust

On Linux the Rust bindings for [libcfjit](../../include/cfjit.h) link
`libcfjit.a` and pthread. The standalone Rust 2024 crate uses the standard
library and adds no steps to the Coffee bootstrap. Before running Cargo,
set `CFJIT_LIB_DIR` to the directory containing the archive. On Windows,
use the directory containing the DLL import library. Add a path dependency
to your application's `Cargo.toml`.

```toml
[dependencies]
cfjit = { path = "/path/to/coffee/coffee/jit/bindings/rust" }
```

The macOS SDK links the static archive for trusted in-process calls. Its portable library has no fresh-process API. The safe process helpers return an error without running the plugin.

## Selecting the linked API

On Windows the default is still the import library and matching DLL.
Set `CFJIT_STATIC=1` to link a threaded static archive. MinGW expects
`libcfjit-static.a`. MSVC expects `cfjit-static.lib` and a static CRT.
For an MSVC application set `RUSTFLAGS=-C target-feature=+crt-static -C link-arg=/STACK:33554432`.
Keep `cfjit.exe` available for worker requests. The serial DLL lacks
required symbols and cannot be substituted for the threaded library.

Opt in to the Cargo features `source` and `prepared` only when linking a
library that exports their functions. The 0.13.1 release lacks these
symbols. A runtime flag cannot repair a missing link dependency.

```rust
use cfjit::{Context, Result};

#[cfg(feature = "source")]
fn example() -> Result<()> {
    let ctx = Context::owner_new()?;
    // This source is trusted and has no imports.
    unsafe {
        ctx.load_source("c def twice(x: int) -> int: return x * 2\n")?;
        assert_eq!(ctx.call_i64("twice", &[21])?, 42);
    }
    ctx.close()
}
```

`load_source` accepts one self-contained unit of at most 1 MiB without
embedded NUL bytes and runs inside the host. With `prepared`, create
`Prepared::new(bytes)` from a trusted, eligible indexed runtime CFLIB
and pass `&image` to `ctx.load_prepared` in each managed context. Both
operations are unsafe under the same trust requirements as `Context::load`.
Dropping the preparation releases its storage after active loads finish.
Modules already loaded remain valid.

## Run in a fresh process

Pass the path of a trusted `cfjit` from the same build as the archive.
Choose the mode explicitly. Both functions use `cfjit_run` with no fallback.

```rust
use cfjit::{Mode, Result, run_i64, run_void};
use std::path::Path;

fn example(exe: &Path, sample: &[u8]) -> Result<()> {
    let mode = Mode::Sandbox { heap_mb: 64 };
    let sum = run_i64(exe, sample, "two", &[20, 22], mode, 5000)?;
    assert_eq!(sum, 42);
    run_void(exe, sample, "clear", &[], mode, 5000)
}
```

- `Mode::Worker` runs native code with host permissions and passes a zero
  heap setting. Use trusted plugins here.
- `Mode::Sandbox { heap_mb }` rejects imports. Linux verifies machine code
  and disables standard streams. Set 0 for the default or 1 to 4096 MiB.
  On Linux the limit applies to the sandbox heap, capped at the image limit.
  Process memory can exceed this amount. On Windows x86-64 the Job Object
  applies a positive limit to process memory.
- Timeouts are in milliseconds, from 0 (unlimited) to 2147483647. Keep
  `SIGCHLD` waitable and let the library reap each child. Consider external
  OS isolation and resource limits for hostile inputs.

## Trusted code in the host

Use `Context::new()?` and `unsafe { ctx.load(data)? }` only with trusted
`.cflib` bytes.
The unsafe methods `call_i64` and `call_void` check signatures before execution.
The caller must ensure the resolved code is memory-safe for the inputs,
supports concurrent use and returns normally. A plugin can crash or exit
the host. Use `map_i64` only for a pure unary integer function, a nonempty
slice and 1 to 16 workers.

Share a context by reference or via `Arc`. A successful `replace` returns a new
module and retires the old one. Keep imported ABIs stable. Call `unload` on
the old handle to release it. `ctx.swap(old, &data)?` reclaims the old mapping
before returning a new handle. End all uses of its addresses before swapping.
A failed replacement leaves the old bindings
intact. Busy operations return -6, except `unload` returns -2 for contention
or remaining imports. Retry after the conflict clears. `close` releases all
modules and `Drop` closes an open context. Stale and foreign handles fail
with -1.

Integer calls take 0 to 8 `i64` values. Trusted `Context::call_f64` takes
0 to 4 `f64` values and returns `f64` on a threaded runtime. It rejects
mixed signatures and `f32` without converting them. Worker and sandbox
protocols remain integer-only. Names and executable paths reject embedded
NULs. Negative plugin results are ordinary `Ok` values. `Error` carries the
status and diagnostic. For process calls, -5 indicates a signal or trap,
-7 a timeout and -8 sandbox policy rejection. See the header for all codes.

## Managed replacement

Create a managed context from the start. Both images must be trusted,
preserve imported ABIs and permit overlapping execution. A module address
must never escape a checked call, even through an integer result.

```rust
use cfjit::{Context, Result};

/// # Safety
/// Supply the trusted sample compiled from this checkout.
unsafe fn example(sample: &[u8]) -> Result<()> {
    let ctx = Context::owner_new()?;
    // The trusted sample has no escaping addresses or external imports.
    let old = unsafe { ctx.load(sample)? };
    let current = unsafe { ctx.owner_replace(old, sample)? };
    ctx.owner_drain()?;
    ctx.unload(current)
}
```

Share `&Context` in scoped threads or clone an `Arc<Context>`. Each method
borrows its inputs for the synchronous call. The native library pins the
executing generation. Copying a `Module` never keeps a mapping alive.
After successful `owner_replace`, use the returned handle and leave the old
one to the library. Its last checked caller releases it. An idle mapping is
freed immediately. Failure preserves the original bindings.

Both shared and exclusive calls can overlap publication. An exclusive call
keeps its original entry and transitive imports across repeated replacements.
Other calls remain blocked until it returns, then use the latest bindings.
`owner_drain()` polls once. Error -6 means publication or reclamation is
pending. Retry later. `Ok(())` can coexist with active calls and mappings
retained by ordinary `replace`. Join callers before closing. Both owner
operations return -1 for an ordinary or closed context.

## Repeated calls and batches

### Version-pinned scopes

Use `with_i64::<N, _>` or `with_f64::<N, _>` on a threaded runtime when a
loop must see one version. Pass `Some(module)` to require the exact live
generation or `None` for the current definition. The registry checks the
signature and pins the code before the callback. A replacement can publish
while the callback continues on its original generation. A later scope
using a retired generation fails with -2.

For repeated scalar calls, enter one scope around the loop. The arity is
part of the Rust type. For example, `two` in `bound_fixture.cf` takes two
integers. If the export is safe for every input the closure can receive,
borrow it as a Rust `Fn` with `callable()`. Each call checks the active
thread, token and signature. The closure borrows the scope and cannot
escape or cross threads. For inputs requiring individual validation, check
them before using `invoke` or the array form `call`.

```rust
use cfjit::{Context, Module, Result};

/// # Safety
/// The module and its imports must be trusted for all input pairs and
/// concurrency, return normally and keep module addresses private.
unsafe fn sum(ctx: &Context, module: Module) -> Result<i64> {
    ctx.with_i64::<2, _>(Some(module), "two", |entry| -> Result<i64> {
        let add = unsafe { entry.callable() };
        (1..=10).try_fold(0, add)
    })?
}
```

Use `batch_into` when the input rows are already available together.

```rust
use cfjit::{Context, Module, Result};

/// # Safety
/// Load the trusted bound_fixture.cf for this context and module.
unsafe fn rows(ctx: &Context, module: Module) -> Result<[i64; 3]> {
    ctx.with_i64::<1, _>(Some(module), "transform", |f| {
        let mut out = [0; 3];
        unsafe { f.batch_into(&[[1], [2], [3]], &mut out)? };
        f.revoke()?;
        Ok(out)
    })?
}
```

The token is thread-local and restricted to the innermost active closure.
`revoke` ends access immediately. Returning from the closure releases the
reservation, including when a Rust panic is caught and resumed. Batch
rows are consecutive fixed-size arrays, with one output per nonempty row
set. The runtime may fuse a verified pure unary integer expression into
a wrapping multiply and add. Other expressions use native calls in order.
In C, pass `cfjit_scope_i64(N)` or `cfjit_scope_f64(N)` as the fourth
argument of `cfjit_with_scope`. Inside the callback,
`cfjit_scope_i64_2(token, 20, 22, &out)` calls the same two-argument entry.
These header helpers cover zero to eight integers and zero to four doubles
and link against the existing scalar symbols.

For a threaded library exporting `cfjit_direct_i64_2`, the same scope
supports `unsafe { entry.direct(20, 22) }` or a borrowed function
`let add = unsafe { entry.direct_callable() };`. The latter requires a
trusted guest that can accept **all** inputs supplied by the host.
Use `(1..=10).try_fold(0, add)` inside the scope. Both methods cover
zero, one or two homogeneous `i64` or `f64` arguments. They pass scalar
values through the platform ABI and still check thread, scope, revocation,
signature and reentry on each call. In C the equivalent invocation is
`cfjit_direct_i64_2(token, 20, 22, &out)`. Keep using `invoke` or
`callable` when linking to an older library.

When publishing an integer entry, the JIT can prove that the whole
function reduces to a constant, a unary affine expression, or an operation
on both inputs followed by scaling and addition. Supported binary
operations are addition, subtraction, multiplication, AND, OR and XOR.
For example, the checked scope can evaluate `7 * (x * y) + 5` directly
with wrapping integer arithmetic. Direct, array and batch calls share the
proof for that generation. The checks and the module pin still apply.
A callback, state access or unsupported instruction keeps the guest call.
Floating-point entries always execute guest code.

### Generate a typed module

From this crate directory, generate the selected public scalar methods
and include the result in the application.

```sh
python3 -B generate.py ../../tests/fixtures/bound_fixture.cf exports.rs --entry two --entry fp2
python3 -B test_generate.py
```

```rust
include!("exports.rs");

/// # Safety
/// The fixture and imports must support all declared scalar input values
/// and concurrent use, return normally and never leak a module address.
unsafe fn example(ctx: &cfjit::Context, module: cfjit::Module) -> cfjit::Result<()> {
    let api = unsafe { Exports::from_module(ctx, module) };
    assert_eq!(api.two(20, 22)?, 42);
    let mut out = [0.0; 2];
    api.fp2_batch(&[[1.0, 0.25], [0.5, 0.75]], &mut out)?;
    assert_eq!(out, [0.75, -0.25]);
    Ok(())
}
```

Without `--entry`, every top-level `c def` must have one supported
homogeneous signature. The generator rejects borrowed values, aggregates,
mixed arguments, omitted types and unsupported arities. It only reads
source declarations. The runtime still verifies the actual loaded entry.
Each generated `with_<name>` method reserves one scope for repeated calls.

### Bound handles

`Context::bind_i64` checks a named integer function once and returns a
copyable `BoundI64` borrowing the context. The same trust requirements as
`call_i64` apply to every invocation. Each invocation still checks the
signature, reserves a live generation and releases the reservation on
return. Replacing or unloading the export invalidates its binding with
code -2. Bind again to select the new version. No pointer to executable
memory or borrowed name escapes the lookup.

```rust
use cfjit::{Context, Result};

/// # Safety
/// Load the trusted bound_fixture.cf image before calling this example.
unsafe fn transform(ctx: &Context) -> Result<()> {
    let entry = ctx.bind_i64("transform", 1)?;
    assert_eq!(unsafe { entry.call(&[2])? }, 44);
    let mut output = [0; 3];
    unsafe { entry.map_into(&[-4, 0, 2], &mut output, 1)? };
    assert_eq!(output, [-4, 28, 44]);
    Ok(())
}
```

Use `entry.map` to allocate a result vector or `entry.map_into` to reuse an
output slice. Both reserve a pure unary entry once for a nonempty batch.
The slices must have the same length. Errors leave the output unchanged.

## Offline integration tests

Run the [shared host tests](../README.md#run-the-integration-tests) first to prepare
the archive, worker and `.cflib` fixtures. For Rust only, start at the repository root.

```sh
fixture="$PWD/coffee/jit/target/test/test_embed"
export CFJIT_LIB_DIR="$fixture/lib" CFJIT_BIN="$fixture/cfjit"
export CFJIT_PLUGIN="$fixture/plugin.cflib" CFJIT_SAMPLE="$fixture/sample.cflib"
export CFJIT_IMPORT="$fixture/ema1.cflib"
export CARGO_TARGET_DIR="$PWD/target/cfjit-rust"
export TMPDIR="$CARGO_TARGET_DIR/work" TMP="$CARGO_TARGET_DIR/work" TEMP="$CARGO_TARGET_DIR/work"
mkdir -p "$TMPDIR"
cargo test --locked --offline -j 1 --manifest-path coffee/jit/bindings/rust/Cargo.toml
```

Select a suite with `--test contexts`, `--test bound`, `--test process` or `--test resources`.
The binding suite compiles `tests/fixtures/bound_fixture.cf` with `coffee2` on PATH,
or accepts a trusted target-specific runtime image in `CFJIT_BOUND`.
Append `--test contexts owner_` to run only the managed replacement tests.
They use `coffee2` on PATH and `std::io::pipe` to exercise a pinned call.
The resource test checks the shared context limit, managed `Drop` and
descriptor counts via `/proc/self/fd`.
