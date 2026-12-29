import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { once } from "node:events";
import { readFileSync } from "node:fs";
import { createInterface } from "node:readline";
import { fileURLToPath, pathToFileURL } from "node:url";

const { CfjitClient, HostError } = await import(pathToFileURL(process.argv[2]));
const host = spawn(process.argv[3], ["--tcp", "127.0.0.1:0"], { stdio: ["ignore", "pipe", "inherit"] });
const exited = once(host, "exit");
const timeout = setTimeout(() => host.kill(), 30000);
try {
  const lines = createInterface({ input: host.stdout });
  const { value } = await lines[Symbol.asyncIterator]().next();
  const match = /^listening tcp:127\.0\.0\.1:(\d+)$/.exec(value);
  assert.ok(match, `unexpected broker startup: ${value}`);
  const client = await CfjitClient.connect({ port: Number(match[1]) });
  try {
    assert.equal(await client.ping(), true);
    assert.equal(await client.caps(), process.platform === "darwin" ? 135 : 255);
    const id = await client.load(readFileSync("price.cflib"));
    assert.deepEqual(await client.listModules(), [id]);
    await assert.rejects(client.callI64("price", 3), HostError);
    assert.equal(await client.callI64("price", 3, 250), 750);
    // A second client sees the same module without loading the native library itself.
    const peer = fileURLToPath(new URL("./peer.py", import.meta.url));
    execFileSync(process.argv[4], ["-I", "-B", peer, process.argv[5], match[1], String(id)],
                 { timeout: 15000 });
    await client.unload(id);
    assert.deepEqual(await client.listModules(), []);
    assert.equal(await client.shutdown(), true);
  } finally {
    client.close();
  }
  assert.deepEqual(await exited, [0, null]);
} finally {
  clearTimeout(timeout);
  host.kill();
}
