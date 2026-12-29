// Exercise capability selection under Node without loading native code.
import assert from "node:assert/strict";
import { pathToFileURL } from "node:url";

const binding = process.argv[2] ? pathToFileURL(process.argv[2]) : new URL("./cfjit.mjs", import.meta.url);

for (const flags of [7n, 135n, 127n, 255n]) {
  const seen = new Set();
  globalThis.Deno = {
    env: { get: () => "/test" },
    build: { os: "darwin" },
    dlopen(_path, declarations) {
      const symbols = {};
      for (const name of Object.keys(declarations)) {
        seen.add(name);
        symbols[name] = () => { throw new Error("unexpected call " + name); };
      }
      if (symbols.cfjit_caps) {
        symbols.cfjit_caps = () => flags;
        symbols.cfjit_owner_new = () => 1n;
        symbols.cfjit_close = () => 0n;
      }
      if (symbols.cfjit_load_source) {
        symbols.cfjit_load_source = (ctx, bytes, n) => {
          assert.equal(ctx, 1n);
          assert.equal(BigInt(bytes.byteLength), n);
          assert.equal(new TextDecoder().decode(bytes), "# café");
          return 2n;
        };
      }
      return { symbols };
    },
  };
  const jit = await import(`${binding}?flags=${flags}`);
  const ctx = await jit.Context.ownerNew();
  try {
    assert.equal(seen.has("cfjit_run"), Boolean(flags & jit.CAP_WORKER));
    assert.equal(seen.has("cfjit_load_source"), Boolean(flags & jit.CAP_SOURCE));
    if (flags & jit.CAP_SOURCE) {
      assert.equal(ctx.loadSource("# café"), 2n);
    } else {
      assert.throws(() => ctx.loadSource("# café"), { code: -8 });
    }
    if (!(flags & jit.CAP_WORKER)) {
      await assert.rejects(jit.runI64(new Uint8Array(), "x", [], { mode: "worker" }), { code: -8 });
    }
  } finally {
    ctx.close();
    delete globalThis.Deno;
  }
}
