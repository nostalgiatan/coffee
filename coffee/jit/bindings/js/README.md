# Coffee JIT JS/TS SDK

Zero-`node-gyp` cross-platform binding over the unified 31-symbol `cfjit.h` ABI.

- **Bun**: uses built-in `bun:ffi` (zero dependencies).
- **Deno**: uses built-in `Deno.dlopen` (zero dependencies).
- **Node.js**: uses optional [`koffi`](https://koffi.dev/) (prebuilt binaries, no `node-gyp`).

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
