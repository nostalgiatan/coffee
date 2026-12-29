# Coffee JIT JS/TS SDK

In an extracted embedding SDK, import the ES modules from `bindings/js`.
Keep each `.d.mts` beside its `.mjs` for TypeScript with NodeNext resolution.
The SDK also ships the original `cfjit.d.ts` for the direct binding.

## Direct calls with cfjit.mjs

Bun uses its built-in `bun:ffi` and Deno uses `Deno.dlopen`. Neither needs
additional dependencies. For Node.js, install the optional
[`koffi`](https://koffi.dev/) package. Its prebuilt binaries need no `node-gyp`.

## Environment

The loader resolves `cfjit_run` only on libraries advertising worker or
sandbox support. macOS supports trusted in-process calls. An unavailable
process mode raises `JitError` with code `-8` before spawning anything.
With `CAP_SOURCE`, `ctx.loadSource(text)` accepts one trusted, self-contained
unit as a string or Uint8Array. It runs in process and rejects imports.

- Set `CFJIT_LIB_DIR` to the absolute path of the SDK's `lib` directory on Linux and macOS, or the SDK root containing `cfjit.dll` on Windows.
- Set `CFJIT_BIN` to the absolute path of the matching `bin/cfjit` (Linux) or `cfjit.exe` (Windows) for `runI64` / `runVoid`.

Save this example beside `cfjit.mjs`. Use only trusted input in a context.
Direct calls use `bigint` for signed 64-bit arguments and results.

```js
import { caps, CAP_SOURCE, Context } from "./cfjit.mjs";

if (!((await caps()) & CAP_SOURCE)) throw new Error("source support required");
const ctx = await Context.ownerNew();
try {
  ctx.loadSource("c def price(q: int, cents: int) -> int:\n    return q * cents\n");
  console.log(ctx.callI64("price", 3n, 250n)); // 750n
} finally {
  ctx.close();
}
```

## Node.js without npm packages

`cfjit_client.mjs` uses Node's built-in networking to talk to a local
`cfjit-host`. With a Rust 2024 toolchain and `CFJIT_LIB_DIR` set as above,
run this from the SDK root. On Windows also put the SDK root on `PATH`
so the host can find the DLL. Use a writable Cargo target directory.

```sh
cargo run --offline --locked --manifest-path bindings/rust/Cargo.toml --bin cfjit-host -- --tcp 127.0.0.1:0
```

Save the following as `client.mjs` in the SDK root. In another terminal,
run `node client.mjs PORT` with the port printed by the broker. Only run
the broker in a trusted local environment. Clients can load native code.
Its JSON protocol uses JS numbers, so keep integers within the safe range.

```js
import { CfjitClient } from "./bindings/js/cfjit_client.mjs";

const client = await CfjitClient.connect({ port: Number(process.argv[2]) });
try {
  console.log(await client.ping()); // true
  await client.shutdown(); // stop this example's dedicated broker
} finally {
  client.close();
}
```
