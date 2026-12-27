# cfjit for Rust

Linux POSIX bindings for [libcfjit](../../include/cfjit.h). This standalone
Rust 2024 crate uses the standard library and links `libcfjit.a` and pthread.
It adds no steps to the Coffee bootstrap. Set `CFJIT_LIB_DIR` to the
directory containing the archive before running Cargo. Add the crate
to a local application's `Cargo.toml` using a path dependency.

```toml
[dependencies]
cfjit = { path = "/path/to/coffee/coffee/jit/bindings/rust" }
```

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
- `Mode::Sandbox { heap_mb }` requests verified code without host callbacks
  or standard streams. Set 0 for the default or 1 to 4096 MiB for the
  sandbox heap ceiling, capped at the image limit. Process memory can exceed this limit.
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
