# TLS 流

[English](README.md)

在 Linux LP64 上，这个可选包提供阻塞式 TLS。只有导入 `tls` 的程序才链接系统
OpenSSL 3 的 `libssl` 和 `libcrypto`。实现使用 Coffee 和原生声明，
OpenSSL 通过内存 BIO 处理 TLS 记录，套接字由 `std.net.TcpStream` 持有。

在 `apps/` 下的应用中，将 `tls = "../../library/tls"` 加入 `[dependencies]`，
用 `tea build --whole -j 1 --compiler "$PWD/../../library/tls/tools/coffee2-tls"` 构建。
脚本将相对搜索目录转为绝对路径供 RUNPATH 使用，并传入 `--pic`，使 Coffee
在通过 `cc` 链接时提供 Linux 所需的 `cf_syscall`。在仓库根目录也可直接运行
`coffee2 app.cf -I "$PWD/library/tls/src" --pic --verify -j 1 -o app`。

```coffee
from std.net import TcpStream
from tls import TlsStream

def open_tls(ip: str, port: int, host: str, ca_file: str) -> TlsStream raises Error:
    let tcp = TcpStream.connect(ip, port)?
    tcp.set_timeout(5000)?
    return TlsStream.client(take tcp, host, ca_file)?
```

- 两个构造函数都接管已连接的阻塞 TCP 流，失败时自动释放。握手前设置 TCP 超时，按单次收发计时。
- 客户端要求 TLS 1.2 及以上、可信证书链和匹配的 SAN。传入不含端口、末尾无点的 ASCII DNS 名时发送 SNI 并验证 DNS SAN。严格点分十进制 IPv4 只验证 IP SAN，不发 SNI。CA 路径传空串使用 OpenSSL 默认信任路径，指定 PEM 文件时只使用该文件。
- `TlsStream.server(take tcp, chain_file, key_file)?` 接收叶证书在前的 PEM 证书链及匹配的未加密 PEM 私钥。仅认证服务端。可用 `server_name()` 读取 SNI，缺省返回空串。
- 用可变流调用 `read(limit)?`、`write_all(&data)?` 和 `close()`。单次最多读 16 KiB，仅收到 TLS close_notify 时返回空串。`set_timeout(ms)?` 更新 TCP 超时。致命错误会关闭流。重复关闭安全，自动释放时也会尝试发送 close_notify，无需等待对端回复。
- 错误码 20 到 24 依次表示初始化、凭据加载、证书验证、协议错误和截断。TCP 错误原样传播。

## HTTPS 客户端

```coffee
from https import https_get

def fetch(ip: str) -> str raises Error:
    let reply = https_get(ip, 443, "example.org", "", "/items", 3000)?
    return clone reply.body
```

使用不带方括号的 IPv4 或 IPv6 地址连接。证书名称仍限 DNS 名或 IPv4 地址。名称同时用于证书身份和 HTTP Host，DNS 名也用于 SNI。自定义请求头或 POST 可用 `https_request(method, ip, port, name, ca_file, target, headers, body, timeout_ms)?`，传入 [std.http_client](../std/src/http_client.cf) 的 `HttpHeaders`。连接有期限，握手、发送和每次读取前按剩余时间设置套接字超时。单次 TLS 调用内部的多次阻塞操作可能超出总预算。测试使用本地私有 CA 和带零字节的分块响应。

## 本机测试

准备好 `coffee2`、`tea`、`cc`、OpenSSL 3 开发库和 `openssl` 命令后，在本目录执行以下命令。

```bash
tea fmt --check src/*.cf tests/test_tls.cf
tea test --compiler "$PWD/tools/coffee2-tls" -j 1 tests/test_tls.cf
```

测试临时生成根证书、中间证书、叶证书和另一套根证书，只连接 127.0.0.1，
仅在测试子进程中覆盖信任路径，退出时清理证书。覆盖 SNI、DNS 与 IP 身份、
不受信证书、超时、明文拒绝、二进制传输、截断与描述符释放。
