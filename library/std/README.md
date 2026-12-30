<a id="coffee-标准库"></a>

# Coffee standard library

English | [简体中文](README.zh-CN.md)

Linux and Windows x86-64 share the public APIs of `std.args`, `std.env`, `std.fs`,
`std.io`, `std.process`, `std.time`, `std.net`, `std.reactor`, `std.http` and `std.encoding`.

The compiler selects `std.platform.*` implementations for the platform that
will run the program. This also applies when cross-compiling.
[Linux](src/platform/linux/) and [Windows](src/platform/windows/) supply the full set.
[macOS](src/platform/macos/) and [FreeBSD](src/platform/freebsd/) supply the clock and
environment adapters for object builds. They share POSIX calls to `clock_gettime`
and `getenv` and copy the current environment value into an owned string.
Each OS selects its own clock IDs. [Time conversion](src/time.cf) checks the
nanosecond range and integer overflow on every platform.

The [FreeBSD](src/platform/freebsd/files.cf) and [macOS](src/platform/macos/files.cf) adapters also let you compile
`std.fs` and `std.io` into objects for linking against libc on the target host.
On Apple Silicon the compiler passes the optional creation mode to `open`
on the stack. The built-in Mach-O linker resolves `open`, `close`, `read`,
`write`, `unlink` and `getattrlist` directly from libSystem.
[`std.fs.create_dir(&path)`](create-dir.md) creates a single directory on Linux, Windows, macOS and FreeBSD. The parent must exist. It returns `True` only for a newly created directory.
[`std.fs.create_dir_all(&path)`](create-dir.md#creating-missing-parents) creates missing parents too. An existing directory counts as success.
[`std.fs.remove_dir(&path)`](create-dir.md) removes one empty directory on the same platforms. It never walks the directory tree.
[`std.fs.rename_path(&source, &destination)`](rename-path.md) renames a file or directory and can replace an existing file.

[`std.fs.remove_file(&path)`](remove-file.md) removes one file and returns
a boolean on Linux, Windows, macOS and FreeBSD. It never walks directories.
Missing adapters fail at import time. Keep the subdirectories intact when
copying the library. The Windows notes apply to executables built with
the built-in PE linker. The JIT exposes fewer host functions.

<a id="tcp-和-http"></a>

## TCP and HTTP

### Bounded HTTPS downloads

```coffee
from std.https import download

def read_manifest(url: &str) -> str raises Error:
    return download(url, 1048576)?
```

The result is the complete response body. The byte limit is inclusive.
The client checks the certificate and hostname, follows only HTTPS
redirects and requires a final 2xx response. Use an HTTPS URL without
credentials or a fragment. Encode spaces in the path as `%20`.
Windows uses WinHTTP. macOS links system libcurl. On Linux build a
dynamic executable with `--no-cc` and provide glibc 2.34+ and
`libcurl.so.4`. The [Tea manager](../../coffee/tea/toolchain/README.md)
shows how a static tool can ship the dynamic client separately within
its executable. For explicit address selection and a custom CA, see
[the TLS client](../tls/README.md).

[std.net](src/net.cf) supports blocking and nonblocking TCP over IPv4 and
[IPv6](tests/test_tcp_ipv6.cf). Supply bare addresses such as `127.0.0.1`
or `::1` and a separate port number. The [literal parser](tests/test_net_ipv6.cf)
accepts compressed IPv6 and dotted tails. It rejects hostnames, brackets
and leading zeros in decimal IPv4 octets. Use separate TCP listeners for
each family. Linux selects the x86-64, AArch64 or RV64 socket ABI at
compile time. TCP, UDP and polling need no access to `/proc/self/exe`.
Windows uses Winsock 2. Sockets close
automatically on scope exit. Use `raises Error` and `?` to propagate failures.

[TCP bind and connect](tests/test_tcp_ipv6_scope.cf) and UDP accept a raw
IPv6 zone such as `fe80::1%3` or `fe80::1%eth0`. Use a decimal 32-bit unsigned
index (`%0` selects the default) or a local interface name. Windows also
accepts interface aliases. Unknown names fail. [`scoped_ipv6(&host)?`](tests/test_net_ipv6_scope.cf)
returns 16 address bytes followed by a four-byte native-order index if a
zone was supplied. `tcp_ipv6(&host)?` still rejects zones.

In [std.udp](src/udp.cf), `UdpSocket.bind(host, 0)?` selects an ephemeral
port. Read it with `socket.port()?`. Bind `::` for [dual stack](tests/test_udp_ipv6.cf)
or `::1` for IPv6 loopback. `send_to(host, port, &data)?` sends one datagram,
even when empty, and returns its byte count. Payload limits are 65,507 bytes
for IPv4 (including mapped destinations) and 65,527 for IPv6.
`recv_from(limit)?` requires a positive limit and returns a `Datagram` with
`host`, `port` and `data`. Mapped peers use dotted IPv4. IPv6 peers retain
nonzero numeric zones. An oversized packet is consumed and raises error 14.
`set_timeout(ms)?` applies to each blocking operation (zero disables it).
Error 11 means timeout or would block. After `set_nonblocking(True)?`, use
[`std.net.poll` on `socket.fd`](tests/test_udp.cf) before retrying.

[std.dns](src/dns.cf) provides `dns_resolve(name, qtype, server, port, timeout_ms)?`.
Choose `dns_a` or `dns_aaaa`, or call `resolve_a` or `resolve_aaaa` with
`qtype` omitted. Supply an ASCII hostname and an explicit IPv4 or IPv6
server address. `DnsAnswer` contains the canonical name (`canonical`),
unique `addresses` in answer order and the minimum `ttl` in seconds across
aliases and matching records. The [UDP resolver](tests/test_dns_loopback.cf)
checks the source, transaction ID and question. Source matching treats
`%0` as the default scope and accepts mapped peers in dotted IPv4 form.
Nonzero scope IDs must match. It follows up to eight CNAME
links within one `timeout_ms` (1–2,147,483,647 ms, error 25 on expiry).
The resolver waits for UDP readiness with a monotonic deadline. An early
wake or a would-block result leaves the deadline unchanged. HTTP maps an
expired DNS lookup to error 408. The resolver rejects truncated replies
and packets over 4,096 bytes. The resolver has no TCP fallback, EDNS or search list.

### Reusing DNS answers

[DnsCache](src/dns_cache.cf) is opt-in. Create a cache with `DnsCache.new(64)?`
and use `cache.resolve(name, dns_a, server, 53, 2000)?` or
`http_cached_get(&mut cache, name, 80, "/", dns_a, server, 53, 2000)?`
from `std.http_dns`. Existing calls still perform fresh queries.
The cache holds 1 to 4096 slots. A hit requires the same normalized name,
record type, server and port. Positive answers expire using the shortest
TTL in the chain. A hit returns an independent copy with the remaining
seconds rounded down. Collisions replace entries. Errors and zero TTL
answers are never stored. Use `cache.clear()` after changing networks.
HTTP still opens a new connection and keeps the original Host header.

### Dynamic libraries

[std.dynlib](dynlib.md) opens native libraries by absolute path or by
system filename. Keep the library alive while using its symbols.

[std.tls](tls.md) owns a native thread key for storing one machine word
per OS thread. Join all users before closing the key.

For [offline packets](tests/test_dns.cf), use `dns_build_query(name, qtype, id)?`
and `dns_parse_response(&data, name, qtype, id)?`. The parser needs a matching
address in that reply. `dns_nameserver(&config)?` selects the first valid
numeric `nameserver`. [`system_nameserver()?`](tests/test_dns_host.cf) reads
`/etc/resolv.conf` on Linux and macOS or checks the first IPv4 DNS entry
from `GetNetworkParams` on Windows. Discovery is optional and has no public
DNS fallback.

<a id="阻塞-tcp"></a>

### Blocking TCP

This function accepts one connection and echoes just the bytes from its first read.

```coffee
from std.net import TcpListener

def echo_once() -> void raises Error:
    listener = TcpListener.bind("127.0.0.1", 8080)?
    with listener.accept()? as peer:
        peer.set_timeout(5000)?
        data = peer.read(4096)?
        peer.write_all(&data)?
```

- `TcpListener.bind(host, 0)` asks the OS to choose a port. Get the assigned
  port with `listener.port()?`. Clients use `TcpStream.connect(host, port)?`.
- `read(limit)?` requires a positive limit and reads up to 1 MiB. A read may
  return fewer bytes than requested. An empty string means the peer shut down
  cleanly. Timeouts and other read failures raise an error. `write_all(&data)?`
  loops until it has written every byte or an error occurs. The peer may
  already have received a prefix on failure.
- `set_timeout(ms)?` applies to each blocking send or receive. Zero restores
  an unlimited wait. The timeout places no deadline on connecting, accepting
  a connection or transferring an entire message.

<a id="非阻塞-tcp"></a>

### Nonblocking TCP

Call `set_nonblocking(True)?` on a listener or connected stream to enable
nonblocking mode. Pass `False` to switch back. The `try_*` methods leave the
receiver's mode unchanged, so they can still wait on a blocking socket.
Use `poll` to wait between attempts. Check `err.code` on a caught `Error`.
A failed mode change raises code 12.

`poll(&fds, &interests, &mut events, count, timeout_ms)?` takes three
`buf<int>` buffers. It processes the first `count` rows. The count must be
nonnegative and fit in all three buffers. The timeout is in milliseconds.
Use zero for an immediate check. Negative timeouts are invalid. Invalid
arguments raise error code 1. A failure in the underlying poll raises code 13.

| Row entry | Meaning |
|---|---|
| `fds[i]` | Copy the socket's `fd` here. The socket keeps ownership. Store `-1` in the row to ignore its interest and clear its output. |
| `interests[i]` | Use 1 to read or accept, 2 to write, or 3 for both. |
| `events[i]` | On success each selected row receives a mask. The flags are 1 for read, 2 for write and 4 for error or hangup. Flag 4 can appear alone or with either readiness flag. Rows with no events receive zero. Entries beyond the selected rows stay unchanged. |

The result counts rows with events. A row with multiple flags counts once.
A timeout with no events returns zero. An invalid descriptor other than `-1`
can yield flag 4. Readiness can be stale by the time you act on it. Even if the
only flag is 4, attempt the operation to drain buffered bytes, detect EOF or
learn the socket error.

- **Connect.** After `TcpStream.connect_nonblocking(host, port)?`, wait for
  write readiness or an error (`(events[i] & 6) != 0`), then call
  `client.finish_connect()?` exactly once before using the stream. Follow this
  sequence even for an immediate connection. A timeout leaves completion
  unconfirmed. Connection failures can surface at either call with code 3.
  The check consumes the pending socket error. A failed check closes the
  stream. Start a new connection to retry.
- **Accept.** Put the listener in nonblocking mode first. `listener.try_accept()?`
  returns a nonblocking stream on success. An empty stream with `fd == -1`
  means no connection is pending. Wait again. An accept failure raises code 10.
- **Read.** `peer.try_read(limit)` attempts one receive capped at 1 MiB.
  A nonpositive limit raises code 1. Code 11 means the read would block.
  Wait for readability and retry. Only EOF returns an empty string.
  A receive failure raises code 4.
- **Write.** `client.try_write(&data, offset)?` attempts one send of up to
  1 MiB starting at the given byte offset. Advance the offset by the returned
  byte count. On an open stream, `offset == len(data)` returns zero. If
  bytes remain and the result is zero, wait for writability and retry. An
  out-of-range offset raises code 1. A closed stream or a failed send raises
  code 5. `write_all` raises code 5 if it cannot make progress.
- **Close.** On a listener or stream, `close()` sets `fd` to `-1`. Repeated
  calls and subsequent cleanup leave the old descriptor alone. Remove any
  copies from your polling table before the OS reuses the descriptor.

<a id="回环示例"></a>

### Loopback example

Save this program as `loopback.cf` in the repository root and run it on Linux
with local loopback access. It asks for an ephemeral port, sends `OK` and a
newline, closes the sender and reads one byte at a time until EOF. Expect one
line of output (`OK`) and exit status 0. Each poll waits up to five seconds.
The program can make several such calls.

```coffee
from std.net import TcpListener, TcpStream, poll
from std import eprintln

def wait_for(fd: int, interest: int) -> void raises Error:
    let fds = new_buf(int, 1)
    let interests = new_buf(int, 1)
    let events = new_buf(int, 1)
    fds[0] = fd
    interests[0] = interest
    let n = poll(&fds, &interests, &mut events, 1, 5000)?
    if n == 0 or (events[0] & (interest | 4)) == 0:
        raise Error(20, "socket not ready")

def loopback() -> void raises Error:
    let listener = TcpListener.bind("127.0.0.1", 0)?
    listener.set_nonblocking(True)?
    let client = TcpStream.connect_nonblocking("127.0.0.1", listener.port()?)?
    wait_for(client.fd, 2)?
    client.finish_connect()?

    while True:
        wait_for(listener.fd, 1)?
        let peer = listener.try_accept()?
        if peer.fd == -1:
            continue
        let data = "OK\n"
        let offset = 0
        while offset < len(data):
            wait_for(client.fd, 2)?
            offset += client.try_write(&data, offset)?
        client.close()

        while True:
            wait_for(peer.fd, 1)?
            try:
                let chunk = peer.try_read(1)
                if len(chunk) == 0:
                    return
                print(chunk)
            except Error as err:
                if err.code != 11:
                    raise err

def main() -> int:
    try:
        loopback()
        return 0
    except Error as err:
        eprintln(clone err.note)
        return 1
```

```sh
mkdir -p target
coffee2 loopback.cf -j 1 --verify --static -o target/loopback
target/loopback
```

### Socket readiness and timers

[Reactor](src/reactor.cf) keeps a fixed set of registrations and reuses the
native poll buffer. One thread drives the loop. The caller owns each socket.

1. Create `let loop = Reactor.new(capacity)?` with a positive slot count.
2. Call `loop.arm(slot, fd, interest, deadline_ns)?` with read (1), write (2)
   or both (3). Use an absolute `monotonic_ns()` deadline or zero for none.
   A timer alone uses `fd = -1`, interest zero and a positive deadline.
3. Call `loop.wait(max_ms)?` with a nonnegative timeout. It returns the
   number of ready slots. Test `loop.events(slot)?` as a bit mask. Read (1),
   write (2), error or hangup (4) and timeout (8) can occur together.
4. Rearm to change interest or renew a deadline. Cancel with
   `loop.cancel(slot)?` before closing a socket. Both operations clear that
   slot's snapshot. An expired deadline stays due until rearmed or cancelled.

See [the server loop](../../apps/cfserver/src/connections.cf) and
[the timer and TCP tests](tests/test_reactor.cf).

<a id="异步任务"></a>

### Async tasks

On Intel and Apple Silicon Macs, the [Darwin adapter](src/platform/macos/net_host.cf)
uses libSystem for IPv4 and IPv6 TCP and `poll`. The same `TcpListener`, `TcpStream`
and `Reactor` code handles blocking calls, nonblocking connect and accept,
timeouts and EOF on all three hosts. [Run the duplex test](tests/test_tcp_loopback.cf)
with `coffee2 library/std/tests/test_tcp_loopback.cf -I library --no-cc -o loop`,
then `./loop`. It opens an ephemeral port on `127.0.0.1`.

[std.tasks](src/tasks.cf) schedules tasks cooperatively on one thread using
`Reactor`. A blocking call stalls every task. See the
[async reference](../../docs/reference/async.md) for `async def` and `await`.

Use `cancel_all()?` to cancel remaining tasks in reverse spawn order.
`close()?` closes the scheduler to new work. Scope exit also closes it.
See the [cleanup tests](tests/test_scheduler_close.cf).

The task frame owns strings and supported resource owners saved at suspension. Completion and cancellation
release them. The [frame tests](tests/test_task_frame.cf) check that growing
the slot buffer preserves the original strings and that cancelled tasks
leave no saved values behind.

1. Create `Scheduler.new(capacity)?` with a positive capacity. Call
   `scheduler.spawn(step, value)?` to get a task ID. The step has type
   `def(&mut Task) -> int` and starts with `task.value` set to `value`.
2. Use `scheduler.tick(max_ms)?` to run at most one segment per ready task.
   It returns the number of segments executed. `max_ms` bounds the wait for events.
   `scheduler.run()?` drives the loop until no tasks remain active.
3. Read the integer result with `scheduler.result(id)?` or cancel an active
   task with `scheduler.cancel(id)?`. Finished and cancelled tasks keep their
   slots until `scheduler.reset()?`, which requires an idle scheduler and
   invalidates all IDs.

Await `yield_now()` to give other tasks a turn or `delay(ms)` to sleep.
`readable(fd, ms)` and `writable(fd, ms)` borrow the socket until resumption
or cancellation. Keep it open and use nonblocking I/O. Timeouts start at
suspension. Check `task.events` for the reactor flags, including timeout (8).
After awaiting `join_task(id)`, check `task.events` for cancellation (4)
before reading the result in `task.joined`. If a cycle leaves every active
task waiting for another task, the scheduler raises error 4.

### HTTP

[std.http](src/http.cf) parses HTTP/1.1 requests and builds length-delimited
responses. The request line and headers together may occupy up
to 16 KiB. The body limit is 1 MiB. Requests must use CRLF, a target starting
with `/` and exactly one valid `Host` header. Body lengths count bytes.
The parser rejects duplicate `Content-Length` headers, `Transfer-Encoding`
and illegal control characters. HTTP/1.1 defaults to reuse. The parser checks
all comma-separated `Connection` tokens case-insensitively. Empty or invalid
tokens yield 400. A `close` or `upgrade` token, or an `Upgrade` header,
disables reuse. This request parser rejects chunked request bodies.

| Call | Result |
|---|---|
| `expected_size(&bytes)?` | Returns -1 until the headers are complete, then the total byte count needed for the request. |
| `request_size(&bytes)?` | Returns -1 until the first request is complete, then its length in bytes. |
| `parse_request(&bytes)?` | Accepts exactly one complete request and returns its `method`, `target`, raw `body` and `keep_alive`. |
| `response_for(status, content_type, &body, keep_alive)?` | Selects `Connection: keep-alive` or `close`. Only reuse if both the request and the server allow it. |
| `response(status, content_type, &body)?` | Builds a response with a content length and `Connection: close`. Supported statuses are 200, 400, 404, 405, 413, 431 and 500. |

[cfserver](../../apps/cfserver/README.md) is a loopback HTTP example that limits
receive time, assembles fragments and handles binary bodies. It serves plain
HTTP only and has no WebSocket endpoint. The [blocking TCP tests](tests/test_net.cf)
and `tests/test_net_async.cf` require local loopback access. The latter covers
backpressure, connection refusal and draining a stream after the sender closes.
On Linux it first lowers the test process's soft file descriptor limit to
zero, checks a timer-only poll, then restores the limit before opening sockets.
The [HTTP tests](tests/test_http.cf) run offline. See [Targeted tests](#targeted-tests)
for the commands.

<a id="http-客户端"></a>

### HTTP client

[std.http_client](src/http_client.cf) makes one synchronous HTTP/1.1 request
per connection. Supply a bare IPv4 or IPv6 literal and a target starting
with `/`. These calls connect directly without DNS. The IPv6 zone is local
to the connection, so `fe80::1%3` on port 8080 yields `Host: [fe80::1]:8080`.
`build_request` rejects zones in a supplied `Host`. The client does not follow
redirects. One `timeout_ms` (1–2,147,483,647 ms) covers connect, writes and reads.

| Call | Request |
|---|---|
| `http_get(ip, port, target, timeout_ms)?` | GET without a body |
| `http_post(ip, port, target, content_type, &body, timeout_ms)?` | POST with a media type and a byte count |
| `http_request(method, ip, port, target, headers, &body, timeout_ms)?` | GET or POST with custom fields from `HttpHeaders.new()` and `headers.add(name, value)?`. The client controls `Host`, framing and connection fields. |

To reuse TCP connections, keep one [HttpPool](src/http_pool.cf) across calls.
In this checkout, `pool.prune_idle()?` closes expired HTTP sockets and returns
the number closed. Call it from the owning event loop during quiet periods.
It does not send requests, clear DNS records or close separate HTTPS sessions.
Normal requests still check expiry automatically.

```coffee
from std.http_pool import HttpPool

let pool = HttpPool.new(8, 30000)?
let first = pool.get("127.0.0.1", 8080, "/health", 5000)?
let second = pool.post("127.0.0.1", 8080, "/echo", "text/plain", "hello", 5000)?
pool.clear()
```

`get`, `post` and `request` take the same arguments as the IP-based functions
above. The pool handles one synchronous HTTP/1.1 request at a time and keeps
one socket per exact IP literal and port. Keep separate pools for unrelated
clients. Set the capacity to 1–256 sockets and the idle limit to 1–2,147,483,647
ms. On each request the pool closes expired sockets and, if full on a miss,
evicts the least recently used one. `clear()` releases all sockets and leaves
the pool usable. Dropping the pool also releases its sockets.

The client only reuses fully framed responses. A close or upgrade signal,
an EOF-delimited body, a protocol error or an I/O error retires the socket.
The client probes idle sockets before sending and never retries a write.
A peer can still close after that probe, so handle request errors even on
a warm connection.

### One owner for DNS, HTTP and HTTPS

Keep a synchronous [WebClient](src/web.cf) per caller. The constructor takes
the HTTP socket capacity, idle time in milliseconds and number of positive
DNS cache slots (1–4096). The example assumes a local DNS server for
`service.test` and a local HTTP service.

```coffee
from std.web import WebClient
from std.dns import dns_a

let client = WebClient.new(8, 30000, 64)?
let local = client.get("127.0.0.1", 8080, "/health", 5000)?
let named = client.get_name("service.test", 80, "/health", dns_a, "127.0.0.1", 53, 5000)?
let data = client.download("https://example.org/", 1048576)?
client.clear()
```

`get` and `post` accept the same arguments as on `HttpPool`. For named HTTP,
`get_name` and `request_name` match `http_dns_get` and `http_dns_request`.
The DNS lookup and HTTP exchange share one deadline. The client checks
the DNS cache before choosing an idle socket. Only the same original Host,
address, port, record type and resolver can reuse it. A TCP connect failure
can advance to the next address before any request bytes are sent.

`download` has the same limit, TLS verification, resolver and platform
timeouts as `std.https.download`. It keeps a separate libcurl handle or
WinHTTP session, so the backend can reuse verified connections. The HTTP
socket count does not bound that backend cache. The client retires the
session on a transfer failure and checks for session inactivity at the next
download. `clear()` releases both transports and the DNS entries. It retains
the configuration. Drop the owner or clear it when replacing trust files.

On Linux and macOS, `WebClient.with_ca(8, 30000, 64, &path)?` sets libcurl's
CA file to an absolute PEM path. Other system trust sources depend on the
TLS backend. Windows uses its trust store and rejects this constructor.
For static Linux HTTP-only programs use `HttpPool` or `std.http_dns` directly.

For hostnames, import the corresponding calls from [std.http_dns](src/http_dns.cf).
Use `dns_a` or `dns_aaaa` from `std.dns` and pass the DNS server IP and port
separately from the HTTP port.

| Call | Request |
|---|---|
| `http_dns_get(name, port, target, qtype, server, server_port, timeout_ms)?` | GET |
| `http_dns_post(name, port, target, content_type, &body, qtype, server, server_port, timeout_ms)?` | POST |
| `http_dns_request(method, name, port, target, headers, &body, qtype, server, server_port, timeout_ms)?` | GET or POST with custom fields |

`Host` preserves the original name, including case and a final dot, and adds
the port unless it is 80. [One deadline](tests/test_http_dns.cf) covers DNS,
TCP connection attempts, writes and reads (timeout error 408). Only a TCP
connect failure (error 3) advances to the next address in answer order.
The client never replays a request after writing starts.

Inspect `HttpResponse.status` even for 4xx and 5xx replies. `headers.get(name)`
returns the first case-insensitive match. `body` holds the decoded bytes.
The client accepts `Content-Length`, chunked transfer or a body ending at
clean EOF. It rejects conflicting lengths and protocol switches (101).
Each body is limited to 1 MiB. The request head and response head each have
a 16 KiB limit. Interim responses and trailers count toward the response
limit. Chunk framing has a separate 64 KiB limit.

For other transports, use `build_request(method, host, target, headers, &body)?`
and `parse_response(&bytes)?`. For fragments, call `HttpResponseParser.new()`
and feed each fragment with `parser.feed(&bytes)?`. Call `parser.finish()?`
only after `True` or clean EOF.

<a id="可选的-tls-和-https"></a>

### Optional TLS and HTTPS

The separate [TLS package](../tls/README.md) requires Linux LP64 and system
OpenSSL 3. Import `TlsStream` from [tls](../tls/src/tls.cf). Set the timeout
on a connected blocking `TcpStream` before handing it to
`TlsStream.client(take tcp, server_name, ca_file)?` or
`TlsStream.server(take tcp, chain_file, key_file)?`. It applies per send or
receive. Both require TLS 1.2 or later. The server takes a PEM chain and a
matching unencrypted PEM key and does not authenticate clients.
Use `read(limit)?`, `write_all(&data)?` and `close()` on the stream.
Reads return up to 16 KiB. An empty read means TLS `close_notify`.
A TCP EOF without that alert raises error 24.

Import `https_get(ip, port, name, ca_file, target, timeout_ms)` or
`https_request(method, ip, port, name, ca_file, target, headers, &body, timeout_ms)`
from [https](../tls/src/https.cf). Both return the same `HttpResponse` as the
HTTP client. HTTPS sets the socket timeout to the remaining budget before
the blocking handshake, the write and each read. The routing address selects
the destination. `name` supplies `Host` and the certificate identity.
Both the TLS and HTTPS clients verify the chain and
match an ASCII DNS name against the DNS SAN with SNI, or an IPv4 address
against the IP SAN without SNI. An empty `ca_file` uses OpenSSL's default
trust paths. A PEM file replaces them.

<a id="websocket-服务端"></a>

### WebSocket server

[std.websocket](src/websocket.cf) handles WebSocket version 13 over blocking
TCP. Set timeouts before `WebSocket.accept(take stream)?`. If an HTTP handler
has read ahead, use `WebSocket.upgrade(take stream, take buffered)?` with all
bytes starting at `GET`, including any following frames. Check the path,
`Origin` and credentials in the application before upgrading. The module
negotiates no subprotocols or extensions and provides no WSS or client handshake.

- `socket.receive()?` returns a `WsFrame` with `opcode`, `fin` and `payload`.
  It reassembles text and binary messages, validates UTF-8 across text
  fragments and reports control frames separately. It answers Ping and
  handles the peer's Close before returning the event.
- Use `send_text(&text)?`, `send_binary(&data)?` or `send(opcode, fin, &payload)?`.
  Messages are limited to 1 MiB. Control frames such as `ping(&data)?` must
  be final and fit in 125 bytes. After `close(code, &reason)?`, keep receiving
  until the peer's Close arrives.
- For manual framing, `upgrade_response(&request)?` accepts exactly one
  bodyless GET. `frame_size(&bytes, True)?` returns -1 for an incomplete
  client frame. Pass exactly one masked frame to `decode_frame(&frame, True)?`
  and use an empty mask in `encode_frame(opcode, fin, &payload, "")?` for replies.

<a id="时间环境和编码"></a>

## Time, environment and encoding

| Module | Usage |
|---|---|
| [std.time](src/time.cf) | Subtract two `monotonic_ns()?` readings to measure elapsed time in nanoseconds. `unix_ms()?` returns milliseconds since 1970-01-01 UTC. System clock adjustments can change this value. |
| [std.env](src/env.cf) | `env_or("MODE", "dev")?` uses the fallback for an absent variable and preserves an empty value. Names must be nonempty and free of NUL and `=`. Linux reads the process's initial environment. Windows reads the current wide-character environment. |
| [std.encoding](src/encoding.cf) | `hex_encode(&data)` and `base64_encode(&data)` accept arbitrary bytes, including NUL. `hex_decode(&text)?` and `base64_decode(&text)?` check lengths, characters and applicable padding rules. Hex output is lowercase. Base64 uses the standard alphabet and canonical padding. |

<a id="导入与运行"></a>

## Imports and running examples

When you run `coffee2` from the repository root, `from std import ...` finds
`library/std/src/std.cf` and `from std.fs import ...` finds `fs.cf` in the
same directory. Other submodules follow the same pattern. From another
directory, add `-I <repo>/library` or `-I <repo>/library/std/src`. The compiler
searches the `-I` paths in order before trying `library/std/src` under the
working directory. A plain `fs.cf` next to the entry file cannot shadow `std.fs`.

- Import names on one line at file scope, for example
  `from std import println as line, eprintln`. Bindings are local to the file.
  With `from std.numbers import *` you can call `format_int(42)` directly.
  With `import std.strings as strings` use `strings.trim(&text)`.
- An unbound direct call such as `print("hello")` imports the standard `print`
  automatically. Local declarations and explicit bindings take precedence.
  Import `print` explicitly to use it as a function value. Other functions,
  including `println`, also need explicit imports.
- Reserve `from ... import ... of c` for C imports such as `from libc import exit of c`.
  In a Tea project, set `include` under `[build]` or `[test]` to configure the
  search paths. See the [module import rules](../../SYNTAX.md#模块导入).

Compile the [configuration example](examples/config.cf) directly. It reads
`config.json` in the working directory and accepts `{"host":"coffee","port":4096}`.
On failure it prints an error and falls back to `localhost:8080`.

This variant reads a nested object. With `{"server":{"host":"localhost","port":8080}}`
as input, it prints `localhost:8080`. The file closes on leaving the `with` block.
The returned string remains valid for decoding.

```coffee
from std.fs import File
from std.json import Json
from std import eprintln

class Endpoint:
    host: str
    port: int

class Config:
    server: Endpoint

def read_text(path: str) -> str raises Error:
    with File.open(path)? as file:
        return file.read()?

def load(path: str) -> Config raises Error:
    let text = read_text(path)?
    return Json.parse<Config>(text)?

def main() -> int:
    try:
        let config = load("config.json")
        print(f"{config.server.host}:{config.server.port}\n")
        return 0
    except Error as err:
        eprintln(clone err.note)
        return 1
```

<a id="文件和输入输出"></a>

## Files and I/O

<a id="读取"></a>

### Reading files

Import `File` with `from std.fs import File` for read-only access. Choose the
interface based on who owns the descriptor.

| Interface | Reading and closing |
|---|---|
| `File.open(path: str) -> File raises Error` and `file.read() -> str raises Error` | The file owns its descriptor. `read(self)` advances the current offset to EOF. Reading again returns an empty string if the file has stayed unchanged. The destructor attempts to close the descriptor once and ignores close errors, preserving any read error. Leave `file.fd` open for the destructor. |
| `read_file(&path) -> str raises Error` in `std.fs` | Opens, reads and closes the file in one call. On a read failure, it adds the path to the original error's `note` and rethrows the error. If the read succeeds but closing fails, it reports `IoCode.Close`. |
| [`std.fs.file_size(&path)`](file-size.md) | Read a regular file’s logical byte length from metadata. Returns -1 for unsupported types and lookup errors. Enforce read limits at read time. |
| [`std.fs.file_metadata(&path)`](file-metadata.md) | Read size in bytes and modification time in Unix milliseconds together. A failed query raises `Error`. |
| [`std.fs.file_modified_ms(&path)`](file-modified.md) | Read a regular file’s modification time in Unix milliseconds. |
| [`std.fs.copy_file(&source, &destination)`](copy-file.md) | Copy a regular file using 64 KiB of buffer space. Existing destinations are never truncated. A failed write can leave a partial new file. |
| `read_file_limited(&path, limit)` in `std.fs` and `read_all_fd_limited(fd, limit)` in `std.io` | Read at most `limit` bytes through EOF. Return `str` or raise `IoCode.TooLarge` after consuming one extra byte. A negative limit raises `IoCode.Read` before reading. The file helper closes its file. The descriptor helper leaves it open. An exact-limit stream can block waiting for EOF or that extra byte. See [boundary tests](tests/test_read_limit.cf). |
| `read_all_fd(fd)` and `read_stdin()` in `std.io` | Both return `str` and declare `raises Error`. They read to EOF from a descriptor or standard input. The caller keeps the descriptor on both success and failure. |

Each operation returns an independent string, empty for an empty file. A failed
read discards partial results. The entire input must fit in memory.

<a id="流式逐行读取"></a>

### Streaming lines

Use `std.fs.LineReader` for large files and pipes. This function reads one
line at a time, preserves blank lines and propagates errors for oversized lines.

```coffee
from std.fs import File, LineReader
from std import println

def read_log(path: str) -> void raises Error:
    with File.open(path)? as file:
        let lines = LineReader.from_fd(file.fd, 65536)?
        while lines.next()?:
            println(f"{lines.number} {lines.text()}")
```

- `LineReader.from_fd(fd, limit)` reads ahead into an 8 KiB buffer. The caller
  owns the descriptor. Keep it open and avoid interleaving reads. Dropping the
  reader early loses any bytes it has buffered but hasn't delivered. Use
  `fd = 0` for standard input.
- `next()` returns `True` for a line and `False` at EOF. `number` counts from 1
  and `text()` returns an independent string. The rules match
  [split_lines](#lines-and-string-maps). LF and CRLF terminators are excluded
  from the byte limit. A lone CR counts as content.
- A zero `limit` allows only empty lines. A negative limit or a failed read
  raises `IoCode.Read`. A failed read stops the reader. For an oversized line,
  the reader skips the entire line, increments the line number and raises
  `IoCode.LineTooLong`. You can catch it and call `next()` again.

For input supplied by a host, [`std.core.lines`](src/core/lines.cf) scans
borrowed `buf<u8>` chunks without importing file or descriptor APIs. It uses
`std.strings.StringBuilder` and needs the usual memory allocation support.
The same scanner handles line boundaries and byte limits in `LineReader`.

1. Start with an empty builder, `LineState.More` and a fixed nonnegative limit.
   Call `scan_line(&chunk, &mut pos, end, &mut line, limit, state)` with
   `0 <= pos <= end <= len(chunk)`. Save the returned state. Invalid bounds
   or a negative limit return `LineState.Invalid` without consuming input.
2. When `line_pending(state)` is true, refill the chunk and reset `pos` to
   zero. Keep the builder and state. A CR at the end of a chunk might still
   be part of a CRLF pair.
3. On `LineState.Ready`, take `line.build()` before scanning again. On
   `LineState.TooLong`, the scanner has discarded that line. Continue at
   the updated `pos` if there are bytes left in the chunk.
4. At clean EOF, call `finish_line(&mut line, limit, state)` to deliver a
   final unterminated line or report overflow. `LineState.End` means no
   lines remain. See the [chunked input tests](tests/test_core_lines.cf).

Run the [JSONL filter](examples/jsonl_filter.cf) from the repository root.
By default it selects rows where `keep` is the boolean `true`. The first
pipeline prints `2 {"keep":true,"id":7}`.

```sh
mkdir -p target
coffee2 library/std/examples/jsonl_filter.cf -j 1 --static -o target/jsonl-filter
printf '%s\n' '{"keep":false}' '{"keep":true,"id":7}' | target/jsonl-filter
printf '%s\n' '{"有效":true,"id":3}' | target/jsonl-filter --field 有效
printf '%s\n' '{"价":-150e-2}' '{"价":"-1.5"}' | target/jsonl-filter --field 价 --equals -1.5
printf '%s\n' '{"state":"ok"}' | target/jsonl-filter --field state --equals '"ok"'
target/jsonl-filter --help
```

`--field NAME` selects a top-level field. `--equals JSON` compares
[scalar type and value](JSON.md#标量比较), so the third pipeline prints only
the first row, which contains a number. Keep the JSON double quotes around
string values. Without `--equals`, the selected field must be boolean.

Invalid options give exit status 64. The filter reports missing fields,
malformed input and lines over 65,536 bytes to standard error and continues.
It exits with 0 even if every line is bad. A read failure gives status 2.
If `write_line_fd` fails, the filter reports the line number and exits with 3.

<a id="写入与追加"></a>

### Writing and appending

For a single write, use `write_file(&path, &data)` to truncate or create a
file, or `append_file(&path, &data)` to append or create one. Both functions
in `std.fs` return `void`, declare `raises Error` and close the file once.
If both writing and closing fail, the write error takes precedence.

For multiple writes, use `FileWriter`. It owns a write-only descriptor.
This function separates two pieces of data with a NUL byte and checks the
result of closing the file before returning.

```coffee
from std.fs import FileWriter

def write_parts(path: str, first: &str, second: &str) -> void raises Error:
    with FileWriter.create(path)? as writer:
        writer.write(first)?
        writer.write("\0")?
        writer.write(second)?
        writer.close()?
```

- `std.fs.path_kind(path: &str)` queries metadata without a shell. It returns
  `PathKind.Regular`, `Directory`, or `Other` on success and `Unknown` for
  empty paths, embedded NULs or lookup errors. Both `is_file(path)` and
  `is_dir(path)` return false for Other and Unknown. POSIX targets follow
  symlinks. Windows reports the directory bit of the entry itself, including
  reparse points. Use ordinary filesystem paths, excluding device names.
  The built-in PE linker supports `GetFileAttributesW` from Kernel32.
  Linux uses `statx` directly. An unavailable syscall returns `Unknown`.
- `FileWriter.create(path: str)` truncates an existing file on open.
  `FileWriter.append(path: str)` preserves its contents and places each
  underlying write at the current end of the file. Both create a missing file,
  return `FileWriter` and declare `raises Error`. File APIs reject NUL in paths.
  Linux, macOS and FreeBSD create files with mode 0666 subject to the umask.
  Windows uses UTF-16 paths, binary mode and non-inheritable descriptors.
- `writer.write(data: &str) -> void raises Error` borrows the string and
  writes its full byte length, including NULs. Empty strings are valid.
  It retries short writes with the remaining bytes. A failure or a write
  that makes no progress raises `IoCode.Write`. Retrying the entire argument
  can duplicate a prefix already written.
- `writer.close() -> void raises Error` requires a mutable borrow. The first
  call marks the writer closed even if it reports `IoCode.Close`. Further
  closes do nothing. All subsequent writes, including empty ones, raise
  `IoCode.Write`. Leave `writer.fd` to the writer. Never close or replace it
  yourself.
- On normal exit from `with`, early return or error propagation, the destructor
  closes any descriptor still open. It ignores close errors and preserves a
  pending error. Call `writer.close()?` explicitly on the success path to
  check for a close failure. A successful close does not guarantee durable
  storage. Multiple writes have no guarantee of atomicity as a group.

<a id="描述符与错误"></a>

### Descriptors and errors

- `std.sys.sys_open` keeps the existing flag numbers. The portable subset
  combines access (0 for read, 1 for write, 2 for both) with create (64),
  exclusive create (128 with 64), truncate (512) and append (1024).
  Truncate and append require write access. [macOS](src/platform/macos/files.cf), [FreeBSD](src/platform/freebsd/files.cf)
  and [Windows](src/platform/windows/files.cf) use the
  [same validation and translation](src/core/files.cf) with different
  native flag values. Linux still accepts native flags outside this subset.
- `std.io` provides `write_all_fd(fd, &text)`. It handles short writes and
  returns whether it wrote all the bytes. The caller closes the descriptor.
  Reads and writes fail on underlying errors without distinguishing `errno`
  values. These APIs give no guarantees of atomic replacement or durability.
- `write_line_fd(fd: int, text: str) -> void raises Error` in `std.io` borrows
  the string and writes it verbatim, then writes one LF. This avoids copying
  the entire string to add a newline. NULs and existing newlines survive.
  An empty string still produces one LF. Failure at either step raises
  `IoCode.Write`. The caller retains the descriptor. A prefix may already
  have been written, and concurrent writers can interleave lines.
- In `std`, `print` and `println` write to standard output, while `eprint`
  and `eprintln` write to standard error. In `std.io`, `write_fd(fd, text)`
  writes to the specified descriptor. These functions use the full byte
  length and ignore write errors. Use `from std import exit` to call
  `exit(code)`.

Import `IoCode` with `from std.io import IoCode`. Compare `err.code` with
`int(IoCode.Open)` (1), `int(IoCode.Read)` (2), `int(IoCode.Write)` (3),
`int(IoCode.Close)` (4), `int(IoCode.LineTooLong)` (5) or `int(IoCode.TooLarge)` (6). The error's
`note` identifies the operation and path or descriptor where applicable.
For a path containing NUL or a write to a closed writer, it gives just the reason.

<a id="json-对象与数组"></a>

## JSON objects and arrays

The `coffee2` driver generates the decoder for `Json.parse<Config>(text)`.
Import just `Json`, or use `from std.json import Json as Codec` and call
`Codec.parse<Config>(text)`. Supply one explicit target type and one text
argument. The decoder evaluates the argument once, reads fields in declaration
order and propagates the reader's original `Error` on failure.

- Roots, fields and elements can be ordinary top-level classes with fields,
  concrete generic classes or arrays. Fields and elements may also be `str`,
  `int`, `float`, `bool`, `i8`, `u8`, `i16`, `u16`, `i32` or `u32`. Narrow integer
  overflow reports `JsonCode.Range` with the field name or array index. See the
  [sensor preview](examples/sensor_preview.cf). For example, `Json.parse<buf<Endpoint>>(text)?`
  reads a list of endpoints and `Json.parse<[int; 2]>(text)?` requires exactly
  two integers. A fixed length must be a positive decimal integer literal.
  Both the length and storage size in bytes must fit in a signed 64-bit integer.
  A borrowed slice `[T]` cannot own the result.
- Each cycle in a recursive model must pass through a variable-length array.
  For example, a `Tree<T>` with `children: buf<Tree<T>>` uses `[]` for a leaf.
  The driver rejects cycles consisting entirely of required objects or fixed
  arrays and generic instantiations that grow without bound. It cannot decode
  empty classes, classes with destructors, inheritance, interfaces, packed classes,
  references, enums, user-defined type aliases or fixed-width numbers.
- To read one direct member, import `json_field_str`, `json_field_int`,
  `json_field_float`, `json_field_bool`, `json_field_object` or `json_field_array`
  from `std.json`. They borrow the text and key. Container readers return an
  independent copy of the original JSON for that value. Index an array with
  `let items = json_array(&text, -1)?`, then use methods such as
  `items.item_str(0)?` to read elements.
- Each field lookup validates the whole object. Reading K fields of an object
  of length N takes O(K × N) time. Each requested field must occur exactly once
  and its typed value cannot be `null`. Extra fields undergo syntax checks only
  and may contain arrays or `null`. Containers can nest up to 128 levels,
  counting the root as level 1.
- The reader validates unescaped keys as UTF-8 and compares their original
  bytes directly, avoiding a temporary string for each key. It compares escaped
  keys by their decoded bytes. Returned strings always own their storage.
- Import `JsonCode` from `std.json` to test `err.code == int(JsonCode.Missing)`.
  Other categories are `Syntax`, `Type`, `Range`, `Depth` and `Duplicate`.
  Byte offsets in nested errors are relative to the current object. See
  [field readers and numeric limits](JSON.md) and the
  [decoder generation rules](../../coffee/driver/JSON_DECODE.md).

<a id="借用转移与清理"></a>

## Borrowing, ownership transfer and cleanup

- Ordinary class parameters (`x: T`), method receivers (`self`) and shared
  references (`&T`) are read-only. They forbid field writes, buffer element
  updates and calls to `mut self` methods. Declare `mut self` to modify the
  receiver or `mut x: T` to modify a parameter. A single call cannot borrow
  the same object for both shared and mutable access.
- A `mut x: T` parameter accepts a writable location or an explicit `&mut value`.
  For example, both `parse_int(&text, value)` and `parse_int(&text, &mut value)`
  are valid. The explicit mutable reference type is `&mut T`. Rebind a
  `mut s: str` parameter with `s = "new"` or `s += "!"`. For `r: &mut str`,
  use `*r = "new"`. String bytes cannot be assigned by index.
- The caller keeps ownership of a borrowed object. You cannot use `del` on it,
  pass it to a `take` parameter or return it as an owned value. A `take x: T`
  parameter takes ownership, so the original value is unavailable after the
  call. Pass `clone x` to keep a copy when the type supports cloning.
- An ordinary or generic class may define `def __drop__(self) -> void`. This method
  takes no type parameters or additional arguments. It cannot raise errors or
  be called manually. Resources with destructors and aggregates containing
  them cannot be cloned. Use `del` to release an ordinary local resource early.
  Normal scope exit, early return and error propagation clean up remaining
  resources in reverse order.
- `with ... as file` limits the resource's lifetime to the block. You can
  borrow it or return the independent string from `file.read()?`. You cannot
  return `file` itself or pass it to a `take` parameter. See the
  [resource contract tests](../../coffee/ir/tests/test_resource_contract.cf).

<a id="错误处理"></a>

## Error handling

The error types in `raises E`, `except E as err` and the parameter of an
`@catch` handler accept the declared type and its subclasses. A call is checked
against the callee's declared error type. For example, `File.open` and
`Json.parse` both declare `raises Error`, so a handler must accept `Error`.
A handler for just one subclass is too narrow. Error codes can overlap across
modules. Handle operations separately when you need to distinguish their source.

The compiler checks only the nearest handler. A type mismatch fails compilation
without searching outer handlers. Inside `try`, call the function directly.
Adding `?` still routes errors to the nearest handler. The function passed to
`@catch(handler)` must accept one error, return the same type as the decorated
function and never raise an error. Without a local handler, declare a compatible
`raises E` and append `?` to the call to propagate the error. `main` can
`raise` directly, but it cannot declare `raises` or propagate an error with `?`.

Save this example as `number.cf`. It reads a decimal integer from a file.
`load_number` propagates file errors and raises an error if parsing fails.
`main` handles argument, file and parsing errors in one place.

```coffee
from std.args import read_args
from std.fs import read_file
from std.strings import trim
from std.numbers import parse_int
from std import println, eprintln

def load_number(path: &str) -> int raises Error:
    let input = read_file(path)?
    let text = trim(&input)
    let value = 0
    if not parse_int(&text, value):
        raise Error(10, "invalid integer")
    return value

def main() -> int:
    try:
        let argv = read_args()
        if argv.length() != 2:
            eprintln("usage: number FILE")
            return 2
        let path = argv.get(1)
        let value = load_number(&path)
        println(f"{value}")
        return 0
    except Error as err:
        eprintln(clone err.note)
        return 1
```

<a id="字符串与集合"></a>

## Strings and collections

Strings preserve embedded NULs. Indices and range bounds count bytes, so a
slice can split a UTF-8 character. Use `bytes_equal` for binary comparisons.
When passing a local string to a function that returns a class instance, write
the borrow explicitly, as in `split(&text, ",")`.

| Module | API | Behavior |
|---|---|---|
| `std.strings` | `str_slice(s, lo, hi)`, `trim(s)` | A slice copies the half-open range and returns an empty string for an invalid range. `trim` removes spaces and bytes 9–13 from both ends. |
| `std.strings` | `ascii_lower`, `ascii_upper`, `eq_ignore_ascii_case` | Fold only ASCII letters. All other bytes stay unchanged. |
| `std.strings` | `rfind`, `strip_prefix`, `strip_suffix` | Return the last byte offset or -1, or remove one matching prefix or suffix. |
| `std.strings` | `find(s, part)`, `find_from(s, part, start)`, `contains`, `starts_with`, `ends_with`, `bytes_equal` | The two search functions return -1 for a missing match or invalid start. The others return booleans. An empty substring matches at every valid start, including the end. |
| `std.strings` | `split(s, sep)`, `join(&fields, sep)`, `replace(s, old, replacement)` | Matching proceeds left to right. Leading, trailing and consecutive separators produce empty fields. Splitting on an empty separator yields one field. An empty `old` leaves the text unchanged. |
| `std.strings` | `StringBuilder.new()`, `append`, `append_byte`, `append_int`, `build`, `length`, `clear` | `append` borrows the string. `append_byte` returns `False` outside 0–255. `build` produces an independent string and `clear` retains capacity. |
| `std.mem` | `IntBuf.new()`, `StrBuf.new()`, `push`, `get`, `pop`, `length`, `clear` | An out-of-bounds read or empty pop returns 0 for integers and an empty string for strings. Check the length first to distinguish these cases. `IntBuf.set(i, x)` returns `False` for an invalid index. |

`StrBuf.push` takes ownership through `take s: str`. Use `words.push(clone text)`
to keep the original. Both `get` and `pop` return independent strings. Use
`clone` for a deep copy of a collection or builder and `take` to transfer it.
Use the methods to keep internal buffers and lengths in sync.

<a id="工具开发"></a>

## Building command-line tools

- **Numbers.** In `std.numbers`, `parse_int(&s, &mut value)` accepts an optional
  sign followed by at least one decimal digit. Whitespace, invalid bytes and
  signed 64-bit overflow cause it to return `False` and leave `value` unchanged.
  Read `value` in a separate statement. `format_int(n)` produces decimal and
  `format_hex(n)` lowercase hexadecimal. Both preserve a minus sign.
  [Radix parsing](tests/test_radix.cf) uses `parse_int_radix(&s, base, value)`
  for bases 2 through 36 with case-insensitive ASCII digits, an optional
  sign and the same range and failure rules. No prefix is stripped.
  In base 16, `0B1` means 177 and `0xB1` fails.
- **Paths.** In `std.path`, `path_join(base, child)` uses the child alone if it
  is absolute. `basename` and `dirname` ignore trailing slashes. With no parent,
  `dirname` returns `.`. `extension` returns the last extension without its dot.
  `file_stem` returns the basename before that last dot, so `a.tar.gz` becomes
  `a.tar` and `a.` becomes `a`. A leading dot alone does not split a name.
  `.hidden`, `.` and `..` stay intact. `is_absolute` tests for a leading slash.
  `path_normalize` merges slashes and resolves `.` and `..`. Absolute paths stop
  at the root. Relative paths keep unresolved leading `..` components. An
  empty result becomes `.` or `/`. These operations inspect bytes only and
  leave symbolic links unresolved.
- **Relative paths.** `relative_path(base, target)` treats `base` as a directory.
  For example, `relative_path("/a/b", "/a/c")` returns `../c`. If only one
  path is absolute or `base` has more unresolved leading `..` components, the
  result is the normalized target. Joining it to `base` may then give a
  different path. See the [path tests](tests/test_path.cf).
- **Hashes.** [std.sha256](src/sha256.cf) provides `sha256(&data)`. It hashes
  all bytes including embedded NULs and returns 64 lowercase hexadecimal digits.
  See the [boundary cases and standard vectors](tests/test_sha256.cf).
- **Arguments.** In `std.args`, `read_args() -> StrBuf raises Error` reads
  `/proc/self/cmdline` on Linux or uses `CommandLineToArgvW` on Windows.
  The result includes the program name. Read failures propagate the original
  error. `parse_cmdline(&raw)` splits NUL-delimited input and keeps empty arguments.
- **Options.** `parse_options(&argv, ["--help"], ["--field"])` returns a
  `StrMap` and declares `raises Error`. It skips the program name. The second
  argument lists flags and the third lists options that require a value.
  Use `options.contains("--help")` to check for a flag and
  `options.get_or("--field", "keep")` to supply a default. Flags map to empty
  strings. Values retain their original text. Supply the value as a separate
  argument. It cannot begin with `-` or consist entirely of whitespace.
  Unknown arguments, repeated options, missing values and empty values raise
  `ArgCode.Unknown`, `Duplicate`, `MissingValue` and `EmptyValue`, respectively.
  See the [argument tests](tests/test_args.cf).
- **Signed values.** `parse_options_signed(&argv, ["--help"], ["--field", "--equals"], ["--equals"])`
  lets options in the fourth list accept a value starting with a minus sign
  and a decimal digit. The caller still validates the full number.

<a id="执行子进程"></a>

### Running subprocesses

```coffee
from std.process import Command

def check_project() -> int raises Error:
    let cmd = Command.new("tea")
    cmd.arg("check")
    return cmd.run()?
```

[Command](src/process.cf) runs a program synchronously. Each `arg` appends a
single argument. Empty strings, spaces, quotes and Unicode text pass through
without shell expansion. An empty program name, a NUL in an argument or
failure to create or wait for a child can raise `Error`.

- Windows launches the executable directly with `CreateProcessW` and closes
  the thread and process handles. A failed `CreateProcessW` returns status 127.
- Linux uses `fork` and `execve`. The child inherits the standard descriptors
  and the initial environment from `/proc/self/environ`. A program name with
  a slash is used as a path. Other names are searched on `PATH`. If the child
  cannot find or execute the program, the result is 127. Signal termination
  gives 128 plus the signal number.

See the [argument and exit status tests](tests/test_process.cf).

<a id="定向测试"></a>

## Targeted tests

Run these commands from `library/std` with versions of `coffee2` and `tea` that
match the sources. The first command runs the TCP loopback and HTTP tests.
Choose the other groups as needed. See the [driver tests](../../coffee/driver/JSON_DECODE.md#相关测试)
for generated model decoders.

```sh
tea test -j 1 tests/test_net.cf tests/test_net_async.cf tests/test_reactor.cf tests/test_http.cf
tea test -j 1 -I src tests/test_file.cf tests/test_fs.cf tests/test_file_writer*.cf tests/test_io.cf
tea test -j 1 tests/test_path_kind.cf tests/test_core_files.cf tests/test_core_lines.cf tests/test_file_modes.cf tests/test_lines.cf tests/test_line_reader.cf
tea test -j 1 -I src tests/test_json*.cf tests/test_filter.cf
tea test -j 1 tests/test_path.cf tests/test_process.cf tests/test_sha256.cf
```

The [file mode test](tests/test_file_modes.cf) checks exclusive creation,
truncation, append and line reads without special devices. For a FreeBSD
object build, run `coffee2 tests/test_file_modes.cf -I .. -j 1 --target=x86_64-freebsd --emit-obj -o modes.o`
from `library/std`. Link and run it on a matching host in a scratch directory.

On Linux, the write tests use `/dev/full` to trigger a write failure. The
short-write test reads `/proc/self/exe` to select the x86-64, AArch64 or RV64
system call numbers. It writes more than a nonblocking pipe can hold and
checks both the error code and the prefix actually written.

<a id="按行读取与字符串映射"></a>

## Lines and string maps

Use `from std.strings import split_lines` to split a borrowed string (`&str`)
into a `StrBuf` of independent lines. Import `read_lines` from `std.fs` for
`read_lines(path: &str) -> StrBuf raises Error`. It reads the whole file using
`read_file` and splits it by the same rules. Open, read and close errors
propagate unchanged.

- LF and CRLF terminate lines. A lone CR is content. Whitespace within a line,
  blank lines and NULs are preserved.
- Empty input produces zero lines, `"\n"` yields one empty line and `"a\n\n"`
  yields `"a"` and `""`. The last line may omit its terminator. Allow enough
  memory for both the original text and the split lines.

Import `StrMap` with `from std.maps import StrMap` for a string hash table
that compares keys byte by byte. Keys and values can contain Unicode text
and embedded NULs, and either can be empty. The map copies both on insertion
and returns independent strings on lookup. Place this example in a function body.

```coffee
let options = StrMap.new()
options.put("port", "8080")
let previous = options.get("port")
let inserted = options.put("port", "4096")
let host = options.get_or("host", "localhost")
```

Here `previous` is `"8080"`, `inserted` is `False` and `host` is `"localhost"`.

| Method | Behavior |
|---|---|
| `entries()` | Return an independent `buf<StrEntry>` snapshot of keys and values in unspecified order. |
| `get_or_insert(key, fallback)`, `pop_or(key, fallback)` | Insert the default on a miss, or remove and return an existing value. An empty value counts as present. |
| `StrMap.new()`, `length()`, `clear()` | Create an empty map, count live keys or clear and release the old table. |
| `put(key: &str, value: &str) -> bool` | Returns `True` for a new key and `False` when replacing an existing value. |
| `contains(key: &str) -> bool`, `remove(key: &str) -> bool` | Check membership or remove a key and report whether it was present. |
| `get(key: &str) -> str`, `get_or(key: &str, fallback: &str) -> str` | A missing key returns an empty string or the given fallback, respectively. A stored empty value never triggers the fallback. |
| `keys() -> StrBuf` | Returns an independent list of keys in unspecified order. |

The implementation uses 32-bit FNV-1a and linear probing. Heavy collisions
can turn a lookup into a linear scan. Use the methods and leave internal
fields untouched. See the [settings example](../../coffee/tea/examples/local/settings/src/settings.cf)
and [local project instructions](../../coffee/tea/README.md#run-the-example).
From `library/std`, run `tea test -j 1 tests/test_maps.cf tests/test_lines.cf`
to check these APIs.
