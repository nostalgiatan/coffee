// Zero-node-gyp cross-platform binding for libcfjit / cfjit.dll.
// Supports Bun (bun:ffi), Deno (Deno.dlopen), and Node.js (optional `koffi`).

export const CAP_THREADED = 1n << 0n;
export const CAP_OWNER = 1n << 1n;
export const CAP_SWAP = 1n << 2n;
export const CAP_WORKER = 1n << 3n;
export const CAP_SANDBOX = 1n << 4n;
export const CAP_FORK_ISOLATED = 1n << 5n;
export const CAP_ASYNC_JOBS = 1n << 6n;
export const CAP_SOURCE = 1n << 7n;

export class JitError extends Error {
  constructor(operation, code, diagnostic) {
    super(`${operation} (${code}): ${diagnostic}`);
    this.name = "JitError";
    this.operation = operation;
    this.code = Number(code);
    this.diagnostic = diagnostic;
  }
}

const _env = (k) =>
  typeof Deno !== "undefined" ? Deno.env.get(k) : process.env[k];

function _libName() {
  const isWin =
    typeof Deno !== "undefined"
      ? Deno.build.os === "windows"
      : process.platform === "win32";
  const isMac =
    typeof Deno !== "undefined"
      ? Deno.build.os === "darwin"
      : process.platform === "darwin";
  return isWin ? "cfjit.dll" : isMac ? "libcfjit.dylib" : "libcfjit.so";
}

function _libPath() {
  const dir = _env("CFJIT_LIB_DIR");
  if (!dir) {
    throw new Error("CFJIT_LIB_DIR must point to the directory containing " + _libName());
  }
  const sep = dir.includes("\\") ? "\\" : "/";
  return dir.replace(/[\\/]+$/, "") + sep + _libName();
}

const _enc = new TextEncoder();
const _dec = new TextDecoder();

function _cstr(s) {
  if (typeof s !== "string" || !s || s.includes("\0")) {
    throw new TypeError("expected a nonempty string without NUL");
  }
  return _enc.encode(s + "\0");
}

function _argsBuf(args) {
  if (args.length > 8) throw new RangeError("expected 0 to 8 i64 arguments");
  const buf = new BigInt64Array(args.length);
  for (let i = 0; i < args.length; i++) buf[i] = BigInt(args[i]);
  return buf;
}

function _errText(buf) {
  const end = buf.indexOf(0);
  return _dec.decode(end >= 0 ? buf.subarray(0, end) : buf);
}

// A portable library can lack process exports entirely. Keep the native
// handles alive for as long as the bound functions, including optional ones.
function _bindExtensions(api, resolve) {
  const flags = BigInt(api.cfjit_caps());
  if (flags < 0n) throw new Error("invalid cfjit_caps result");
  for (const [name, mask] of [["cfjit_run", CAP_WORKER | CAP_SANDBOX], ["cfjit_load_source", CAP_SOURCE]]) {
    if (flags & mask) api[name] = resolve(name);
  }
  return api;
}

function _withLibraries(open, base, optional) {
  const primary = open(base);
  const libraries = [primary];
  return _bindExtensions({ ...primary.symbols, _libraries: libraries }, name => {
    const lib = open({ [name]: optional[name] });
    libraries.push(lib);
    return lib.symbols[name];
  });
}

let _apiPromise = null;

async function _loadApi() {
  if (_apiPromise) return _apiPromise;
  _apiPromise = (async () => {
    const path = _libPath();
    if (typeof Bun !== "undefined") {
      const { dlopen, FFIType, JSCallback } = await import("bun:ffi");
      const symbols = _withLibraries(spec => dlopen(path, spec), {
        cfjit_caps: { args: [], returns: FFIType.i64 },
        cfjit_new: { args: [], returns: FFIType.i64 },
        cfjit_owner_new: { args: [], returns: FFIType.i64 },
        cfjit_owner_replace: { args: [FFIType.i64, FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_owner_drain: { args: [FFIType.i64], returns: FFIType.i64 },
        cfjit_close: { args: [FFIType.i64], returns: FFIType.i64 },
        cfjit_register: { args: [FFIType.i64, FFIType.ptr, FFIType.ptr], returns: FFIType.i64 },
        cfjit_load: { args: [FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_replace: { args: [FFIType.i64, FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_swap: { args: [FFIType.i64, FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_unload: { args: [FFIType.i64, FFIType.i64], returns: FFIType.i64 },
        cfjit_call_i64v: { args: [FFIType.i64, FFIType.ptr, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_call_void: { args: [FFIType.i64, FFIType.ptr, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_map_i64: { args: [FFIType.i64, FFIType.ptr, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
      }, {
        cfjit_load_source: { args: [FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
        cfjit_run: { args: [FFIType.ptr, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.ptr, FFIType.i64, FFIType.ptr, FFIType.i64, FFIType.i64, FFIType.i64, FFIType.ptr, FFIType.i64], returns: FFIType.i64 },
      });
      return {
        ...symbols,
        _makeCallback(fn, arity) {
          const cb = new JSCallback(fn, {
            args: Array(arity).fill(FFIType.i64),
            returns: FFIType.i64,
          });
          return { ptr: cb.ptr, release: () => cb.close() };
        },
      };
    }
    if (typeof Deno !== "undefined") {
      const symbols = _withLibraries(spec => Deno.dlopen(path, spec), {
        cfjit_caps: { parameters: [], result: "i64" },
        cfjit_new: { parameters: [], result: "i64" },
        cfjit_owner_new: { parameters: [], result: "i64" },
        cfjit_owner_replace: { parameters: ["i64", "i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_owner_drain: { parameters: ["i64"], result: "i64" },
        cfjit_close: { parameters: ["i64"], result: "i64" },
        cfjit_register: { parameters: ["i64", "buffer", "pointer"], result: "i64" },
        cfjit_load: { parameters: ["i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_replace: { parameters: ["i64", "i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_swap: { parameters: ["i64", "i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_unload: { parameters: ["i64", "i64"], result: "i64" },
        cfjit_call_i64v: { parameters: ["i64", "buffer", "buffer", "i64", "buffer", "buffer", "i64"], result: "i64" },
        cfjit_call_void: { parameters: ["i64", "buffer", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_map_i64: { parameters: ["i64", "buffer", "buffer", "i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
      }, {
        cfjit_load_source: { parameters: ["i64", "buffer", "i64", "buffer", "i64"], result: "i64" },
        cfjit_run: { parameters: ["buffer", "buffer", "i64", "buffer", "buffer", "i64", "buffer", "i64", "i64", "i64", "buffer", "i64"], result: "i64" },
      });
      return {
        ...symbols,
        _makeCallback(fn, arity) {
          const cb = new Deno.UnsafeCallback(
            { parameters: Array(arity).fill("i64"), result: "i64" },
            fn,
          );
          return { ptr: cb.pointer, release: () => cb.close() };
        },
      };
    }
    const koffi = (await import("koffi")).default;
    const lib = koffi.load(path);
    const api = {
      cfjit_caps: lib.func("int64_t cfjit_caps()"),
      cfjit_new: lib.func("int64_t cfjit_new()"),
      cfjit_owner_new: lib.func("int64_t cfjit_owner_new()"),
      cfjit_owner_replace: lib.func("int64_t cfjit_owner_replace(int64_t, int64_t, void*, int64_t, void*, int64_t)"),
      cfjit_owner_drain: lib.func("int64_t cfjit_owner_drain(int64_t)"),
      cfjit_close: lib.func("int64_t cfjit_close(int64_t)"),
      cfjit_register: lib.func("int64_t cfjit_register(int64_t, void*, void*)"),
      cfjit_load: lib.func("int64_t cfjit_load(int64_t, void*, int64_t, void*, int64_t)"),
      cfjit_replace: lib.func("int64_t cfjit_replace(int64_t, int64_t, void*, int64_t, void*, int64_t)"),
      cfjit_swap: lib.func("int64_t cfjit_swap(int64_t, int64_t, void*, int64_t, void*, int64_t)"),
      cfjit_unload: lib.func("int64_t cfjit_unload(int64_t, int64_t)"),
      cfjit_call_i64v: lib.func("int64_t cfjit_call_i64v(int64_t, void*, void*, int64_t, void*, void*, int64_t)"),
      cfjit_call_void: lib.func("int64_t cfjit_call_void(int64_t, void*, void*, int64_t, void*, int64_t)"),
      cfjit_map_i64: lib.func("int64_t cfjit_map_i64(int64_t, void*, void*, int64_t, void*, int64_t, void*, int64_t)"),
      _makeCallback: (() => {
        const protos = new Map();
        return (fn, arity) => {
          let proto = protos.get(arity);
          if (!proto) {
            const params = Array(arity).fill("int64_t").join(", ");
            proto = koffi.pointer(koffi.proto(`int64_t cfjit_cb_${arity}(${params})`));
            protos.set(arity, proto);
          }
          const cb = koffi.register(fn, proto);
          return { ptr: cb, release: () => koffi.unregister(cb) };
        };
      })(),
    };
    return _bindExtensions(api, name => name === "cfjit_load_source"
      ? lib.func("int64_t cfjit_load_source(int64_t, void*, int64_t, void*, int64_t)")
      : lib.func("int64_t cfjit_run(void*, void*, int64_t, void*, void*, int64_t, void*, int64_t, int64_t, int64_t, void*, int64_t)"));
  })();
  return _apiPromise;
}

export async function caps() {
  const api = await _loadApi();
  return BigInt(api.cfjit_caps());
}

export class Context {
  #api;
  #handle;
  #callbacks = [];

  constructor(api, handle) {
    this.#api = api;
    this.#handle = handle;
  }

  static async create() {
    const api = await _loadApi();
    const h = BigInt(api.cfjit_new());
    if (h === 0n) throw new JitError("cfjit_new", 0, "context capacity or handles exhausted");
    return new Context(api, h);
  }

  static async ownerNew() {
    const api = await _loadApi();
    const h = BigInt(api.cfjit_owner_new());
    if (h === 0n) throw new JitError("cfjit_owner_new", 0, "context capacity or handles exhausted");
    return new Context(api, h);
  }

  #open() {
    if (this.#handle === 0n) throw new JitError("context", -1, "context is closed");
    return this.#handle;
  }

  #checked(op, invoke) {
    const err = new Uint8Array(4096);
    const rc = BigInt(invoke(err, BigInt(err.length)));
    if (rc < 0n) throw new JitError(op, rc, _errText(err));
    return rc;
  }

  close() {
    if (this.#handle === 0n) return;
    const rc = BigInt(this.#api.cfjit_close(this.#handle));
    if (rc !== 0n) {
      throw new JitError("cfjit_close", rc, rc === -6n ? "context is busy" : "invalid context");
    }
    for (const cb of this.#callbacks) cb.release();
    this.#callbacks = [];
    this.#handle = 0n;
  }

  // Synchronous-stack-only host callback registration. Intentionally does not
  // expose registerParallel because JS runtimes are single-threaded.
  register(name, fn, arity = 1) {
    if (typeof fn !== "function") throw new TypeError("callback must be a function");
    if (!Number.isInteger(arity) || arity < 0 || arity > 8) {
      throw new RangeError("arity must be an integer in 0..8");
    }
    const h = this.#open();
    const cname = _cstr(name);
    const cb = this.#api._makeCallback(fn, arity);
    const rc = BigInt(this.#api.cfjit_register(h, cname, cb.ptr));
    if (rc !== 0n) {
      cb.release();
      throw new JitError("cfjit_register", rc, "failed to register host callback");
    }
    this.#callbacks.push(cb);
  }

  load(data) {
    const h = this.#open();
    return this.#checked("cfjit_load", (err, n) =>
      this.#api.cfjit_load(h, data, BigInt(data.byteLength), err, n));
  }

  loadSource(source) {
    const h = this.#open();
    if (!this.#api.cfjit_load_source) throw new JitError("cfjit_load_source", -8, "source unavailable");
    const data = typeof source === "string" ? _enc.encode(source) : source;
    if (!(data instanceof Uint8Array)) throw new TypeError("expected string or Uint8Array");
    return this.#checked("cfjit_load_source", (err, n) =>
      this.#api.cfjit_load_source(h, data, BigInt(data.byteLength), err, n));
  }

  replace(mod, data) {
    const h = this.#open();
    return this.#checked("cfjit_replace", (err, n) =>
      this.#api.cfjit_replace(h, BigInt(mod), data, BigInt(data.byteLength), err, n));
  }

  ownerReplace(mod, data) {
    const h = this.#open();
    return this.#checked("cfjit_owner_replace", (err, n) =>
      this.#api.cfjit_owner_replace(h, BigInt(mod), data, BigInt(data.byteLength), err, n));
  }

  ownerDrain() {
    const rc = BigInt(this.#api.cfjit_owner_drain(this.#open()));
    if (rc !== 0n) {
      throw new JitError("cfjit_owner_drain", rc, rc === -6n ? "publication or reclamation pending" : "expected a managed context");
    }
  }

  swap(mod, data) {
    const h = this.#open();
    return this.#checked("cfjit_swap", (err, n) =>
      this.#api.cfjit_swap(h, BigInt(mod), data, BigInt(data.byteLength), err, n));
  }

  unload(mod) {
    const rc = BigInt(this.#api.cfjit_unload(this.#open(), BigInt(mod)));
    if (rc !== 0n) {
      throw new JitError("cfjit_unload", rc, rc === -2n ? "busy or still imported" : "invalid context or module");
    }
  }

  callI64(name, ...args) {
    const h = this.#open();
    const cname = _cstr(name);
    const vec = _argsBuf(args);
    const out = new BigInt64Array(1);
    this.#checked("cfjit_call_i64v", (err, n) =>
      this.#api.cfjit_call_i64v(h, cname, vec, BigInt(args.length), out, err, n));
    return out[0];
  }

  callVoid(name, ...args) {
    const h = this.#open();
    const cname = _cstr(name);
    const vec = _argsBuf(args);
    this.#checked("cfjit_call_void", (err, n) =>
      this.#api.cfjit_call_void(h, cname, vec, BigInt(args.length), err, n));
  }

  mapI64(name, inputs, workers = 1) {
    const h = this.#open();
    const cname = _cstr(name);
    const src = inputs instanceof BigInt64Array ? inputs : BigInt64Array.from(inputs, BigInt);
    const dst = new BigInt64Array(src.length);
    this.#checked("cfjit_map_i64", (err, n) =>
      this.#api.cfjit_map_i64(h, cname, src, BigInt(src.length), dst, BigInt(workers), err, n));
    return dst;
  }
}

async function _invoke(data, name, args, out, options) {
  if (!options || (options.mode !== "worker" && options.mode !== "sandbox")) {
    throw new TypeError("options.mode must be 'worker' or 'sandbox'");
  }
  const api = await _loadApi();
  const flag = options.mode === "sandbox" ? CAP_SANDBOX : CAP_WORKER;
  if (!api.cfjit_run || !(BigInt(api.cfjit_caps()) & flag)) {
    throw new JitError("cfjit_run", -8, "execution mode unavailable");
  }
  const exe = options.exe ?? _env("CFJIT_BIN");
  if (!exe) throw new Error("CFJIT_BIN or options.exe is required");
  const mode = options.mode === "sandbox" ? 1n : 0n;
  const timeoutMs = BigInt(options.timeoutMs ?? 0);
  const heapMb = BigInt(options.heapMb ?? 0);
  const err = new Uint8Array(4096);
  const rc = BigInt(
    api.cfjit_run(
      _cstr(exe),
      data,
      BigInt(data.byteLength),
      _cstr(name),
      _argsBuf(args),
      BigInt(args.length),
      out,
      mode,
      timeoutMs,
      heapMb,
      err,
      BigInt(err.length),
    ),
  );
  if (rc < 0n) throw new JitError("cfjit_run", rc, _errText(err));
}

export async function runI64(data, name, args, options) {
  const out = new BigInt64Array(1);
  await _invoke(data, name, args, out, options);
  return out[0];
}

export async function runVoid(data, name, args, options) {
  await _invoke(data, name, args, null, options);
}
