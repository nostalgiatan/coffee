import assert from "node:assert/strict";
import fs from "node:fs";
import { CfjitClient } from "./cfjit_client.mjs";

const socketPath = process.env.CFJIT_HOST_SOCKET;
const pluginPath = process.env.CFJIT_WORKER_PLUGIN;
assert.ok(socketPath, "CFJIT_HOST_SOCKET is required");
assert.ok(pluginPath, "CFJIT_WORKER_PLUGIN is required");

const plugin = fs.readFileSync(pluginPath);
const client = await CfjitClient.connect({ socketPath });
try {
  assert.equal(await client.ping(), true);
  assert.equal((await client.caps()) & 127, 127);
  const mod = await client.load(plugin);
  assert.ok(mod > 0);
  assert.equal(await client.callI64("eight", 1, 2, 3, 4, 5, 6, 7, 8), 204);
  await client.callVoid("clear");
  await client.unload(mod);
  console.log("JS CfjitClient integration test PASSED");
} finally {
  client.close();
}
