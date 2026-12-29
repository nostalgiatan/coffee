# Coffee JIT JS/TS SDK

The binding targets the threaded Coffee JIT and runs without `node-gyp`.

Bun uses its built-in `bun:ffi` and Deno uses `Deno.dlopen`. Neither needs
additional dependencies. For Node.js, install the optional
[`koffi`](https://koffi.dev/) package. Its prebuilt binaries need no `node-gyp`.

## Environment

The loader resolves `cfjit_run` only on libraries advertising worker or
sandbox support. macOS supports trusted in-process calls. An unavailable
process mode raises `JitError` with code `-8` before spawning anything.
With `CAP_SOURCE`, `ctx.loadSource(text)` accepts one trusted, self-contained
unit as a string or Uint8Array. It runs in process and rejects imports.

- `CFJIT_LIB_DIR`: directory containing `libcfjit.so` (Linux), `libcfjit.dylib` (macOS), or `cfjit.dll` (Windows).
- `CFJIT_BIN`: path to the matching `cfjit` / `cfjit.exe` executable for `runI64` / `runVoid`.

## Quick example

```js
import { caps, CAP_SANDBOX, Context, runI64 } from "./cfjit.mjs";

const features = await caps();
const ctx = await Context.ownerNew();
const mod = ctx.load(cflibBytes);
const val = ctx.callI64("compute", 7n);
ctx.close();

if (features & CAP_SANDBOX) {
  const isolated = await runI64(cflibBytes, "compute", [7n], { mode: "sandbox", timeoutMs: 5000 });
}
```
