# `cfjit-host` Cross-Process Broker

`cfjit-host` lets clients in Python, JS/TS, Rust, Go and other languages share one managed Coffee JIT context. The standalone Rust binary (`src/bin/cfjit-host.rs`) creates the context with `cfjit::Context::owner_new()` and listens on a Unix domain socket or a loopback TCP address. Use port `0` to let the OS choose an available port. The binary needs no external dependencies.

On startup, `cfjit-host` prints a readiness line to stdout (`listening unix:<path>` or `listening tcp:<addr>`).

## Wire protocol

Each message starts with a 4-byte little-endian `u32` length, followed by a UTF-8 JSON object. The strict recursive-descent parser accepts both `\uXXXX` escapes and UTF-8.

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
- Set `workers` in `1..=16` and, in sandbox mode, `heap_mb` in `0..=4096`.

## Start the broker

```sh
# Linux / macOS
CFJIT_LIB_DIR=/path/to/lib cargo run --manifest-path coffee/jit/bindings/rust/Cargo.toml \
  --bin cfjit-host -- --socket /tmp/cfjit.sock

# Cross-platform TCP loopback (Windows, macOS, Linux; port 0 picks a free port)
CFJIT_LIB_DIR=/path/to/lib cargo run --manifest-path coffee/jit/bindings/rust/Cargo.toml \
  --bin cfjit-host -- --tcp 127.0.0.1:0
```
