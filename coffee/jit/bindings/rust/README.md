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

Calls take 0 to 8 `i64` values. Names and executable paths reject embedded
NULs. Negative plugin results are ordinary `Ok` values. `Error` carries the
status and diagnostic. For process calls, -5 indicates a signal or trap,
-7 a timeout and -8 sandbox policy rejection. See the header for all codes.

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

Select a suite with `--test contexts`, `--test process` or `--test resources`.
The resource test checks descriptor counts via `/proc/self/fd`.
