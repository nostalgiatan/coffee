# cfserver

English · [简体中文](README.zh-CN.md)

The cfserver HTTP/1.1 example listens only on `127.0.0.1`. One thread handles up to
32 connections using [nonblocking TCP](../../library/std/src/net.cf) and
[Reactor](../../library/std/src/reactor.cf). HTTP/1.1 connections stay open for
up to 100 requests by default. Use this server locally. It has no TLS.

<a id="用法"></a>

## Try it

Run the following in this directory with `tea` and `coffee2` on PATH. The
[manifest](coffee.toml) points to the standard library in this checkout.

```bash
tea build -j 1
target/build/cfserver --port 8080
```

On Windows, run `.\cfserver.exe --port 8080` from the SDK directory.
Visit `http://127.0.0.1:8080/health` in a browser or use an HTTP client.

| Request | Response body |
|---|---|
| `GET /health` | `ok` followed by a newline |
| `GET /` | `cfserver` followed by a newline |
| `POST /echo` | The exact request bytes as `application/octet-stream` |

The default port is 8080. Pass `--port 0` to select a free port and read it
from the first output line. `--once` closes after one request and exits.
`--help` prints usage. The exit code is 64 for invalid arguments and 1 for
startup or listener failure, or a client I/O failure in one-shot mode.

## How concurrency works

The [event loop](src/connections.cf) keeps a separate request buffer, response,
write offset and deadline for each client. Each ready client makes at most one
read or write per iteration. When all slots are occupied the loop stops
polling the listener until a slot opens. Pending connections remain in the OS
backlog. Both the request and response have independent five-second deadlines.
The next read budget starts once the previous reply drains. A fragment
never resets it. Idle connections close quietly. Mid-message timeouts and
I/O errors close the affected client and log to stderr.

[Routing](src/server.cf) compares the exact target. Unknown targets return 404
and unsupported methods on known targets return 405. Include a Content-Length
in bytes for request bodies. The [parser](../../library/std/src/http.cf)
limits headers to 16 KiB and bodies to 1 MiB (431 and 413 respectively).
Malformed messages and partial requests ending in EOF yield 400 and close.
A client can send several requests together. The server keeps an offset
into one 8 KiB read, then parses the next frame only after sending the
previous reply. This bounds memory and preserves response order.
`Connection: close`, an upgrade request or the request limit ends reuse.
Send `Connection: close` if your client reads until EOF.

<a id="构建与测试"></a>

## Test

```bash
tea fmt --check src/*.cf tests/*.cf
tea check -j 1
tea test -j 1
tea build -j 1
tools/loopback.sh target target/build/cfserver
tools/concurrent.sh target target/build/cfserver
```

The Tea tests exercise the parser, routing and connection state without sockets.
The Bash scripts use real loopback connections on ephemeral ports. They check
binary data, duplicate lengths, a stalled POST alongside a later GET, all
32 slots completing in reverse order, disconnects, large replies and timeouts.
[The stress client](tools/stress.cf) first checks a fragmented POST, ordered
pipelining and the 100-request limit, then times waves of 32 connections.
Run `tools/stress.sh /path/to/compiler-directory 16` on Linux.

To test the Windows SDK from Linux, use a project-local Wine prefix.

```bash
export WINEPREFIX="$PWD/target/wine"
tools/loopback.sh target wine ../../target/win64/cfserver.exe
tools/concurrent.sh target wine ../../target/win64/cfserver.exe
```
