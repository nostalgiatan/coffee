// Zero-dependency JS/TS client for the cross-process `cfjit-host` daemon.
// Works on Node.js, Bun, and Deno (node:net compatibility).

import net from "node:net";

export class HostError extends Error {
  constructor(code, message) {
    super(`cfjit-host (${code}): ${message}`);
    this.name = "HostError";
    this.code = code;
  }
}

export class CfjitClient {
  #socket;
  #pending = [];
  #buf = Buffer.alloc(0);
  #callbacks = new Map();

  constructor(socket) {
    this.#socket = socket;
    socket.on("data", (chunk) => this.#onData(chunk));
    socket.on("error", (err) => this.#failAll(err));
    socket.on("close", () => this.#failAll(new Error("cfjit-host closed connection")));
  }

  static connect({ socketPath, host, port } = {}) {
    return new Promise((resolve, reject) => {
      const target = socketPath ? { path: socketPath } : { host: host ?? "127.0.0.1", port };
      const sock = net.createConnection(target, () => resolve(new CfjitClient(sock)));
      sock.once("error", reject);
    });
  }

  #failAll(err) {
    while (this.#pending.length) {
      this.#pending.shift().reject(err);
    }
  }

  #onData(chunk) {
    this.#buf = Buffer.concat([this.#buf, chunk]);
    while (this.#buf.length >= 4) {
      const len = this.#buf.readUInt32LE(0);
      if (this.#buf.length < 4 + len) return;
      const payload = this.#buf.subarray(4, 4 + len).toString("utf8");
      this.#buf = this.#buf.subarray(4 + len);
      let resp;
      try {
        resp = JSON.parse(payload);
      } catch (err) {
        const waiter = this.#pending.shift();
        if (waiter) waiter.reject(err);
        continue;
      }
      if (resp.op === "callback") {
        const fn = this.#callbacks.get(resp.name);
        const value = fn ? Number(fn(...(resp.args ?? []))) : 0;
        const body = Buffer.from(JSON.stringify({ op: "callback_ret", value }), "utf8");
        const hdr = Buffer.allocUnsafe(4);
        hdr.writeUInt32LE(body.length, 0);
        this.#socket.write(Buffer.concat([hdr, body]));
        continue;
      }
      const waiter = this.#pending.shift();
      if (!waiter) continue;
      try {
        if (!resp.ok) {
          waiter.reject(new HostError(resp.code ?? -1, resp.error ?? "unknown error"));
        } else {
          waiter.resolve(resp);
        }
      } catch (err) {
        waiter.reject(err);
      }
    }
  }

  #request(obj) {
    const body = Buffer.from(JSON.stringify(obj), "utf8");
    const hdr = Buffer.allocUnsafe(4);
    hdr.writeUInt32LE(body.length, 0);
    return new Promise((resolve, reject) => {
      this.#pending.push({ resolve, reject });
      this.#socket.write(Buffer.concat([hdr, body]));
    });
  }

  close() {
    this.#socket.end();
  }

  async ping() {
    return Boolean((await this.#request({ op: "ping" })).pong);
  }

  async caps() {
    return Number((await this.#request({ op: "caps" })).caps);
  }

  async register(name, fn, arity = 1) {
    if (typeof fn !== "function") throw new TypeError("callback must be a function");
    this.#callbacks.set(name, fn);
    return Number((await this.#request({ op: "register_cb", name, arity })).slot);
  }

  async listModules() {
    return (await this.#request({ op: "list_modules" })).modules;
  }

  async load(data) {
    const b64 = Buffer.from(data).toString("base64");
    return Number((await this.#request({ op: "load", data: b64 })).module);
  }

  async replace(module, data) {
    const b64 = Buffer.from(data).toString("base64");
    return Number((await this.#request({ op: "replace", module, data: b64 })).module);
  }

  async drain() {
    return Boolean((await this.#request({ op: "drain" })).drained);
  }

  async unload(module) {
    await this.#request({ op: "unload", module });
  }

  async callI64(name, ...args) {
    if (args.length > 8) throw new RangeError("expected 0 to 8 i64 arguments");
    return (await this.#request({ op: "call_i64", name, args: args.map(Number) })).value;
  }

  async callVoid(name, ...args) {
    if (args.length > 8) throw new RangeError("expected 0 to 8 i64 arguments");
    await this.#request({ op: "call_void", name, args: args.map(Number) });
  }

  async mapI64(name, inputs, workers = 1) {
    return (await this.#request({ op: "map_i64", name, inputs: inputs.map(Number), workers })).values;
  }

  async runI64(exe, data, name, args = [], { mode = "worker", timeoutMs = 0, heapMb = 0 } = {}) {
    if (args.length > 8) throw new RangeError("expected 0 to 8 i64 arguments");
    const b64 = Buffer.from(data).toString("base64");
    return (await this.#request({
      op: "run_i64",
      exe,
      data: b64,
      name,
      args: args.map(Number),
      mode,
      timeout_ms: timeoutMs,
      heap_mb: heapMb,
    })).value;
  }

  async runVoid(exe, data, name, args = [], { mode = "worker", timeoutMs = 0, heapMb = 0 } = {}) {
    if (args.length > 8) throw new RangeError("expected 0 to 8 i64 arguments");
    const b64 = Buffer.from(data).toString("base64");
    await this.#request({
      op: "run_void",
      exe,
      data: b64,
      name,
      args: args.map(Number),
      mode,
      timeout_ms: timeoutMs,
      heap_mb: heapMb,
    });
  }

  async shutdown() {
    return Boolean((await this.#request({ op: "shutdown" })).shutting_down);
  }
}
