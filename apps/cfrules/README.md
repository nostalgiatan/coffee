# cfrules

English · [简体中文](README.zh-CN.md)

On Linux, cfrules calculates shipping charges on `127.0.0.1`. You can change
the free shipping threshold while the server runs, then check which rule is active.

Use **trusted local code only**. Each evaluation runs in a child process
with inherited permissions and a one-second wait limit.

## Change the free shipping threshold

Run these commands in `apps/cfrules` in one Bash session with `tea`,
`coffee2` and `curl` on `PATH` and port 18080 free.

```bash
tea build -j 1
coffee2 examples/standard.cf --emit-lib=runtime --verify -j 1 -o target/current.cflib
coffee2 examples/holiday.cf --emit-lib=runtime --verify -j 1 -o target/holiday.cflib
target/build/cfrules --rule target/current.cflib --port 18080 &
pid=$!
```

Wait for `Listening on http://127.0.0.1:18080`. The [standard rule](examples/standard.cf)
charges 500 cents on a subtotal of 3000 cents. These requests print
`ok generation=1` and `500`.

```bash
base=http://127.0.0.1:18080
curl -q --noproxy '*' -fsS "$base/health"
curl -q --noproxy '*' -fsS --data-binary 3000 "$base/eval"
```

Replace the file at the original path and signal the server.

```bash
mv target/holiday.cflib target/current.cflib
kill -HUP "$pid"
```

Wait for `cfrules: loaded generation=2` on stderr. The [holiday rule](examples/holiday.cf)
lowers the threshold from 5000 to 2500 cents. The same requests now print
`ok generation=2` and `0`. Stop the server after checking the result.

```bash
curl -q --noproxy '*' -fsS "$base/health"
curl -q --noproxy '*' -fsS --data-binary 3000 "$base/eval"
kill -TERM "$pid"
wait "$pid"
```

## Rule and server lifecycle

Export `c def rule(x: int) -> int` in a nonempty Linux CFL2 file of at most
1 MiB. The [loader](src/rules.cf) builds a separate JIT context and calls
`rule(0)` before accepting it. Any returned integer passes the probe.
Startup requires a valid rule. On `SIGHUP`, a failed load or probe logs
the reason and keeps the current generation. Fix the file and signal
again. The server handles signals between connections. `SIGINT` and
`SIGTERM` stop it after the current exchange.

`--port` accepts 0–65535. The default 0 selects a free port and prints
the address. `--max-requests` accepts 1–1,000,000 and defaults to 10,000.
Each accepted connection counts, including malformed requests and timeouts.
`--help` prints usage.

## HTTP/1.1

Send one request per connection with a `Host` header. The input limit is
4096 bytes including headers, with two seconds to read the request.
Replies are newline-terminated UTF-8 plain text.

| Request | Body | Successful reply |
| --- | --- | --- |
| `GET /health` | Empty | `ok generation=N` |
| `POST /eval` | One signed decimal 64-bit integer, up to 20 bytes, with `Content-Length` | The rule's decimal result |

An optional `+` or `-` may precede the digits. Omit whitespace and the
trailing newline. Invalid input returns 400. Unknown targets including
`/reload` return 404 and wrong methods on known targets return 405.
Oversized requests return 413, incomplete headers at the limit return
431, and rule execution failures return 500.

## Tests

```bash
tea test -j 1 tests/test_protocol.cf
tea test -j 1 tests/test_loopback.cf
```

The [protocol test](tests/test_protocol.cf) covers fragments and input
limits. The [loopback test](tests/test_loopback.cf) invokes `coffee2` on
`PATH`, checks rejected replacements and 18 successful reloads, then
checks shutdown and the connection limit.
