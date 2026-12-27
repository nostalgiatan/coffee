# Coffee JIT JS/TS SDK

The binding runs without `node-gyp` on all supported platforms. It uses
a subset of the original 31-symbol `cfjit.h` ABI.

Bun uses its built-in `bun:ffi` and Deno uses `Deno.dlopen`. Neither needs
additional dependencies. For Node.js, install the optional
[`koffi`](https://koffi.dev/) package. Its prebuilt binaries need no `node-gyp`.

## Environment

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

const mode = (features & CAP_SANDBOX) !== 0n ? "sandbox" : "worker";
const isolated = await runI64(cflibBytes, "compute", [7n], { mode, timeoutMs: 5000 });
```
