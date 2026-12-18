# `cfjit-host` Cross-Process Broker

`cfjit-host` is a zero-dependency Rust binary (`src/bin/cfjit-host.rs`) that holds a single managed Coffee JIT context (`cfjit::Context::owner_new()`) and exposes it to multiple languages (Python, JS/TS, Rust, Go, etc.) over a Unix domain socket or TCP loopback (including ephemeral port `0`).

On startup, `cfjit-host` prints a readiness line to stdout (`listening unix:<path>` or `listening tcp:<addr>`).

## Wire protocol

Each message is a **4-byte little-endian `u32` length prefix** followed by a UTF-8 JSON object (parsed by a strict recursive-descent parser with full `\uXXXX` / UTF-8 support):

- `{"op":"ping"}` -> `{"ok":true,"pong":true}`
- `{"op":"caps"}` -> `{"ok":true,"caps":127}`
- `{"op":"list_modules"}` -> `{"ok":true,"modules":[1]}`
- `{"op":"load","data":"<base64 .cflib>"}` -> `{"ok":true,"module":1}`
- `{"op":"replace","module":1,"data":"<base64 .cflib>"}` -> `{"ok":true,"module":1}` (deferred `owner_replace`)
- `{"op":"drain"}` -> `{"ok":true,"drained":true}`
- `{"op":"unload","module":1}` -> `{"ok":true,"module":1}`
- `{"op":"call_i64","name":"eight","args":[1,2,3,4,5,6,7,8]}` -> `{"ok":true,"value":204}`
- `{"op":"call_void","name":"clear","args":[]}` -> `{"ok":true,"done":true}`
- `{"op":"map_i64","name":"transform","inputs":[1,2,3],"workers":4}` -> `{"ok":true,"values":[...]}`
- `{"op":"run_i64","exe":"...","data":"<base64>","name":"eight","args":[...],"mode":"sandbox","timeout_ms":5000,"heap_mb":64}` -> `{"ok":true,"value":204}`
- `{"op":"run_void", ...}` -> `{"ok":true,"done":true}`
- `{"op":"shutdown"}` -> `{"ok":true,"shutting_down":true}` (gracefully exits and removes Unix socket)

## Limits & safety

- Maximum frame size: `64 MiB`
- Maximum concurrent clients: `64` (excess connections receive `-6`)
- Per-connection read/write timeout: `30s`
- `workers` must be in `1..=16`; `heap_mb` in `0..=4096` (sandbox mode)

## Start the broker

```sh
# Linux / macOS
CFJIT_LIB_DIR=/path/to/lib cargo run --manifest-path coffee/jit/bindings/rust/Cargo.toml \
  --bin cfjit-host -- --socket /tmp/cfjit.sock

# Cross-platform TCP loopback (Windows, macOS, Linux; port 0 picks a free port)
CFJIT_LIB_DIR=/path/to/lib cargo run --manifest-path coffee/jit/bindings/rust/Cargo.toml \
  --bin cfjit-host -- --tcp 127.0.0.1:0
```
