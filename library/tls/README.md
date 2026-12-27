# TLS streams

[简体中文](README.zh-CN.md)

On Linux LP64, import this package for blocking TLS. Only programs importing `tls` link
the system OpenSSL 3 libraries (`libssl` and `libcrypto`). The package uses
Coffee and native declarations. OpenSSL processes records through memory
BIOs while `std.net.TcpStream` owns the socket.

Add `tls = "../../library/tls"` under `[dependencies]` in an app under
`apps/`. Use `tea build --whole -j 1 --compiler "$PWD/../../library/tls/tools/coffee2-tls"`.
The wrapper resolves relative include paths for RUNPATH and passes `--pic`
so Coffee supplies the Linux `cf_syscall` stub when linking through `cc`.
For a direct build from the repository root use `coffee2 app.cf -I "$PWD/library/tls/src" --pic --verify -j 1 -o app`.

```coffee
from std.net import TcpStream
from tls import TlsStream

def open_tls(ip: str, port: int, host: str, ca_file: str) -> TlsStream raises Error:
    let tcp = TcpStream.connect(ip, port)?
    tcp.set_timeout(5000)?
    return TlsStream.client(take tcp, host, ca_file)?
```

- Both constructors consume a connected blocking stream even on failure.
  Set the TCP timeout before the handshake. It applies per send or receive.
- The client requires TLS 1.2 or later, a trusted chain and a matching SAN.
  Pass an ASCII DNS name without a port or trailing dot for SNI and DNS
  verification. Strict dotted IPv4 uses IP SAN verification without SNI.
  An empty CA path selects OpenSSL default trust paths. A PEM file replaces them.
- `TlsStream.server(take tcp, chain_file, key_file)?` takes a PEM chain
  (leaf first) and its matching unencrypted PEM key. It authenticates the
  server only. `server_name()` returns SNI or an empty string.
- Use a mutable stream for `read(limit)?`, `write_all(&data)?` and `close()`.
  Reads return up to 16 KiB and only return empty on TLS close_notify.
  `set_timeout(ms)?` updates TCP timeouts. Fatal errors close the stream.
  Close is idempotent. Drop also attempts close_notify without waiting for a reply.
- Error codes 20–24 indicate setup, credential loading, certificate verification,
  protocol failure and truncation respectively. TCP errors propagate.

## HTTPS client

```coffee
from https import https_get

def fetch(ip: str) -> str raises Error:
    let reply = https_get(ip, 443, "example.org", "", "/items", 3000)?
    return clone reply.body
```

Use a bare IPv4 or IPv6 address for routing. The certificate name still
accepts DNS names or IPv4 literals. The name supplies the certificate
identity and HTTP Host, plus SNI for a DNS name. For custom headers or a
POST body use `https_request(method, ip, port, name, ca_file, target, headers, body, timeout_ms)?`
with `HttpHeaders` from [std.http_client](../std/src/http_client.cf).
Connect uses a deadline. Before the handshake, write and each response read,
the remaining budget becomes the socket timeout. Multiple blocking operations
inside a single TLS call can exceed the overall budget. The test uses a
local server with a private CA and a chunked response containing a NUL byte.

## Local test

With `coffee2`, `tea`, `cc`, OpenSSL 3 development libraries and the
`openssl` CLI available, run from this directory.

```bash
tea fmt --check src/*.cf tests/test_tls.cf
tea test --compiler "$PWD/tools/coffee2-tls" -j 1 tests/test_tls.cf
```

The test creates a temporary root, intermediate, leaf and unrelated root.
It confines connections to 127.0.0.1, overrides trust paths in the child
and removes the fixtures on exit. It checks SNI, DNS and IP identity,
trust failures, timeouts, plaintext rejection, binary transfers, truncation
and descriptor cleanup.
