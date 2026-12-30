# Coffee 标准库

[English](README.md) | 简体中文

Linux 和 Windows x86-64 共用 `std.args`、`std.env`、`std.fs`、`std.io`、`std.process`、`std.time`、`std.net`、`std.reactor`、`std.http` 和 `std.encoding` 的公开接口。

编译器按程序的目标平台查找 `std.platform.*` 的实现。目标目录中缺少实现时，编译器会报告导入错误。[Linux](src/platform/linux/) 和 [Windows](src/platform/windows/) 提供上述接口。

[macOS](src/platform/macos/) 和 [FreeBSD](src/platform/freebsd/) 对象编译可使用时钟和环境变量适配器。它们共用 POSIX 的 `clock_gettime` 和 `getenv` 调用，各自选择时钟编号，环境变量会复制为独立字符串。

FreeBSD 和 macOS 还提供文件打开模式转换，可用 `std.fs` 读写和追加文件。Apple Silicon 上的 `open` 由编译器直接按 Darwin 变参约定生成。内置 Mach-O 链接器可直接解析 `open`、`close`、`read`、`write`、`unlink` 和 `getattrlist`。[`std.fs.remove_file(&path)`](remove-file.md) 在 Linux、Windows、macOS 与 FreeBSD 上删除单个文件并返回布尔值，不递归删除目录。

所有平台共用[时间换算与溢出检查](src/time.cf)。[打开标志转换](src/core/files.cf)和[分块逐行解析](src/core/lines.cf)不依赖文件描述符。解析器跨分块保留 CRLF 和超长行状态，仍需运行时提供内存分配。

复制标准库时，请保留子目录结构。Windows 说明适用于内置 PE 链接生成的程序，JIT 可用的宿主函数更少。

## TCP 和 HTTP

### 限制响应大小的 HTTPS 下载

```coffee
from std.https import download

def read_manifest(url: &str) -> str raises Error:
    return download(url, 1048576)?
```

成功时返回完整响应体，大小可以等于上限。客户端校验证书和主机名，只跟随 HTTPS 重定向，最终状态码必须是 2xx。网址不能带用户名、密码或片段，路径中的空格用 `%20` 表示。

Windows 使用 WinHTTP，macOS 链接系统 libcurl。Linux 用 `--no-cc` 构建动态可执行文件，需要 glibc 2.34 及以上版本和 `libcurl.so.4`。[Tea](../../coffee/tea/toolchain/README.md) 演示了如何将动态下载程序打包进静态工具。如果需要指定连接地址和 CA 文件，可用 [TLS 客户端](../tls/README.zh-CN.md)。

[std.net](src/net.cf) 支持阻塞与非阻塞 IPv4 和 [IPv6 TCP](tests/test_tcp_ipv6.cf)。地址与端口分开传入，例如 `127.0.0.1` 或 `::1`。[解析器](tests/test_net_ipv6.cf)接受压缩 IPv6 和点分十进制尾段，拒绝域名、方括号和带前导零的 IPv4 字段。TCP 的两种地址族请分别监听。Linux 在编译时根据目标架构选择 x86-64、AArch64 或 RV64 的系统调用号。TCP、UDP 和轮询均无需访问 `/proc/self/exe`。Windows 使用 Winsock 2。套接字在离开作用域时自动关闭，调用失败可用 `raises Error` 和 `?` 传播。

[TCP 绑定和连接](tests/test_tcp_ipv6_scope.cf)以及 UDP 都接受带作用域的 IPv6 地址，例如 `fe80::1%3` 或 `fe80::1%eth0`。`%` 后可写十进制 32 位无符号索引（`%0` 选用默认作用域）或本机接口名。Windows 也接受接口别名。未知名称会报错。[`scoped_ipv6(&host)?`](tests/test_net_ipv6_scope.cf) 返回 16 字节地址，若指定作用域则追加 4 字节本机字节序的索引。`tcp_ipv6(&host)?` 仍拒绝作用域后缀。

[std.udp](src/udp.cf) 的 `UdpSocket.bind(host, 0)?` 选择临时端口，调用 `socket.port()?` 可查询。绑定 `::` 可用[双栈](tests/test_udp_ipv6.cf)，`::1` 仅用于 IPv6 回环。`send_to(host, port, &data)?` 每次发送一个数据报，允许空包，返回发送字节数。IPv4（含映射地址）和 IPv6 的载荷上限分别为 65,507 和 65,527 字节。`recv_from(limit)?` 要求上限为正数，返回含 `host`、`port` 和 `data` 的 `Datagram`。映射地址以点分十进制 IPv4 返回，IPv6 地址保留非零数字作用域。超限数据报会被丢弃并抛出错误 14。`set_timeout(ms)?` 对每次阻塞收发生效，零表示无限等待。错误 11 表示超时或操作会阻塞。调用 `set_nonblocking(True)?` 后，可用 [`std.net.poll` 等待 `socket.fd` 就绪](tests/test_udp.cf)再重试。

解析器按单调时钟的截止时间等待 UDP 就绪。提前唤醒或套接字暂不可读写时，继续使用原截止时间。HTTP 将 DNS 超时转换为错误 408。接收 DNS 应答时，`%0` 表示默认作用域，映射地址与对应的 IPv4 地址等价。非零作用域编号必须一致。

[std.dns](src/dns.cf) 提供 `dns_resolve(name, qtype, server, port, timeout_ms)?`。`qtype` 选 `dns_a` 或 `dns_aaaa`，也可调用 `resolve_a` 或 `resolve_aaaa` 省略该参数。传入 ASCII 主机名并显式指定 DNS 服务器的 IPv4 或 IPv6 地址。`DnsAnswer` 包含规范名 `canonical`、按应答顺序去重的 `addresses`，以及别名链和匹配记录中的最小 `ttl`（秒）。[UDP 解析器](tests/test_dns_loopback.cf)核对来源、事务 ID 和查询内容，最多跟随 8 跳 CNAME，所有查询共用一个 `timeout_ms`（1 至 2,147,483,647 毫秒，超时抛出错误 25）。拒绝截断或超过 4,096 字节的应答，不支持 TCP 回退、EDNS 或搜索域列表。

### 复用 DNS 应答

从 `std.dns_cache` 导入 [DnsCache](src/dns_cache.cf)，调用 `DnsCache.new(64)?` 创建缓存，再用 `cache.resolve(name, dns_a, server, 53, 2000)?` 查询。也可以从 `std.http_dns` 导入 `http_cached_get`，调用 `http_cached_get(&mut cache, name, 80, "/", dns_a, server, 53, 2000)?`。原有接口仍会发起新查询。

缓存容量为 1 到 4096 个槽位。规范化主机名、记录类型、服务器和端口全部一致才会命中。有效期取别名链最短 TTL，命中时返回独立副本，剩余秒数向下取整。发生冲突时替换旧记录，错误和零 TTL 应答不缓存。切换网络后可用 `cache.clear()` 清空缓存。HTTP 仍然建立新连接，保留原始 Host。

### 动态库

[std.dynlib](dynlib.md) 支持按绝对路径或系统库文件名加载。使用符号时必须保持库句柄有效。

[std.tls](tls.md) 提供原生线程键，每个操作系统线程独立保存一个机器字。关闭键之前须等待所有使用者退出。

[离线处理报文](tests/test_dns.cf)可用 `dns_build_query(name, qtype, id)?` 和 `dns_parse_response(&data, name, qtype, id)?`，当前应答须含匹配地址。`dns_nameserver(&config)?` 选择首个有效的 IP 格式 `nameserver`。[`system_nameserver()?`](tests/test_dns_host.cf) 在 Linux 和 macOS 上读取 `/etc/resolv.conf`，在 Windows 上检查 `GetNetworkParams` 返回的首个 IPv4 DNS 条目。可按需调用，不会回退到公共 DNS。

### 阻塞 TCP

下面的函数接受一个连接，只回显第一次读取的字节。

```coffee
from std.net import TcpListener

def echo_once() -> void raises Error:
    listener = TcpListener.bind("127.0.0.1", 8080)?
    with listener.accept()? as peer:
        peer.set_timeout(5000)?
        data = peer.read(4096)?
        peer.write_all(&data)?
```

- `TcpListener.bind(host, 0)` 请求动态端口，`listener.port()?` 返回实际端口。客户端调用 `TcpStream.connect(host, port)?`。
- `read(limit)?` 要求正数上限，最多读取 1 MiB，可能少于请求长度。空串表示对端正常关闭，超时或其他读取错误会抛错。`write_all(&data)?` 循环写入，失败前可能已写出部分数据。
- `set_timeout(ms)?` 控制单次阻塞收发，0 表示无限等待。它不限制连接和接受连接，也不保证整个消息在给定时间内完成。

### 非阻塞 TCP

监听器和已连接的流都可用 `set_nonblocking(True)?` 切换到非阻塞模式，传 `False` 恢复阻塞。`try_*` 方法本身不切换调用方的模式，在阻塞套接字上仍可能等待。使用 `poll` 等待就绪，避免反复空转。捕获 `Error` 后查看 `err.code`。切换模式失败的错误码为 12。

`poll(&fds, &interests, &mut events, count, timeout_ms)?` 接收三个 `buf<int>`。只处理前 `count` 行，`count` 须非负且不超过任一缓冲区的长度。超时按毫秒计，0 表示立即检查，负值无效。参数无效抛出错误码 1，底层轮询失败抛出 13。

| 每行的值 | 含义 |
|---|---|
| `fds[i]` | 填入套接字的 `fd`，所有权仍归套接字。填 `-1` 跳过该行，忽略其关注位并将结果置零。 |
| `interests[i]` | 1 等待可读或可接受连接，2 等待可写，3 同时关注两者。 |
| `events[i]` | 成功时覆盖为位掩码。1 可读，2 可写，4 出错或挂断。4 可以单独出现，也可以与其他位并存。无事件时为 0，`count` 以外的元素保持原值。 |

返回值是有事件的行数，同一行有多个事件也只计一次。超时无事件返回 0。除 `-1` 外，无效描述符可能触发标志 4。就绪状态可能在操作前失效。即使只有标志 4，也要尝试相应操作，才能读完缓冲数据、识别 EOF 或发现实际错误。

- **连接。** `TcpStream.connect_nonblocking(host, port)?` 返回后，即使连接立即成功，也要先等待可写或异常（`(events[i] & 6) != 0`），再调用一次 `client.finish_connect()?`。超时不能当作连接成功。连接失败可在发起时或完成时报告错误码 3。完成检查会取走套接字上待处理的错误。检查失败会关闭流，重试需新建连接。
- **接受。** 先把监听器设为非阻塞。`listener.try_accept()?` 成功时返回非阻塞流，暂无连接时返回 `fd == -1` 的空流，稍后再等。接受失败的错误码为 10。
- **读取。** `peer.try_read(limit)` 只接收一次，每次最多 1 MiB。`limit` 小于等于 0 时报错，错误码为 1。暂时无数据抛出错误码 11，等待可读后重试。空串只表示 EOF，其他读取失败为 4。
- **写入。** `client.try_write(&data, offset)?` 从字节偏移量开始尝试发送一次，最多 1 MiB，返回实际发送的字节数。用返回值推进偏移量。流打开且偏移量等于 `len(data)` 时返回 0，仍有数据却返回 0 时等待可写后重试。偏移量越界报 1，流已关闭或写入失败报 5。`write_all` 无法继续写入时也报 5。
- **关闭。** 监听器和流的 `close()` 将 `fd` 置为 `-1`，重复关闭或随后析构都不会再次关闭旧描述符。若保存了 `fd` 的副本，请在系统复用描述符前将其从轮询表移除。

### 回环示例

把下面的程序保存为仓库根目录的 `loopback.cf`，在允许本机回环的 Linux 上运行。它请求动态端口，发送 `OK` 和一个换行符，关闭发送端，再逐字节读到 EOF。预期输出一行 `OK`，退出码为 0。每次轮询最多等待 5 秒，整个程序可以经历多次轮询。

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

### 套接字就绪和定时器

[Reactor](src/reactor.cf) 用一个线程维护固定数量的槽位，复用原生轮询缓冲区。调用方持有套接字。

1. 用 `Reactor.new(capacity)?` 建立事件循环，容量为正数。
2. 用 `loop.arm(slot, fd, interest, deadline_ns)?` 注册读（1）、写（2）或读写（3）事件。截止时间是 `monotonic_ns()` 的绝对纳秒值，0 表示不设期限。纯定时器使用 -1、0 和正截止时间。
3. 用 `loop.wait(max_ms)?` 等待非负毫秒数，返回就绪槽位数。`loop.events(slot)?` 的读（1）、写（2）、异常或挂断（4）、超时（8）可同时出现。
4. 重新注册可改变关注项和期限。关闭套接字前先 `loop.cancel(slot)?`。两种操作都会清除此槽旧事件，过期的定时器会一直就绪直到重新注册或取消。

见[服务端事件循环](../../apps/cfserver/src/connections.cf)与[定时器和回环测试](tests/test_reactor.cf)。

### 异步任务

Intel 和 Apple Silicon 上的 [Darwin 适配层](src/platform/macos/net_host.cf)使用 libSystem 提供 IPv4 和 IPv6 TCP 和 `poll`。与 Linux、Windows 共用 `TcpListener`、`TcpStream` 和 `Reactor`，支持阻塞与非阻塞操作、超时和 EOF。[双向回环测试](tests/test_tcp_loopback.cf)在 `127.0.0.1` 上使用临时端口。

[std.tasks](src/tasks.cf) 基于 `Reactor` 在单线程上协作调度任务。阻塞调用会让所有任务停顿。`async def` 和 `await` 的用法见[异步任务参考](../../docs/reference/async.zh-CN.md)。

`cancel_all()?` 逆序取消未完成任务，`close()?` 关闭调度器并拒绝新任务。作用域结束时也会自动关闭，详见[清理测试](tests/test_scheduler_close.cf)。

挂起期间由任务帧持有保存的字符串和受支持的资源。任务完成或取消时释放这些字符串。[任务帧测试](tests/test_task_frame.cf)验证槽位扩容后字符串的地址不变，取消任务后不再持有保存的值。

1. 用正容量调用 `Scheduler.new(capacity)?`，再用 `scheduler.spawn(step, value)?` 获取任务 ID。`step` 的类型为 `def(&mut Task) -> int`，`task.value` 的初值为 `value`。
2. 每次 `scheduler.tick(max_ms)?` 对每个就绪任务最多执行一段，返回实际执行的段数。`max_ms` 限制等待事件的时间。`scheduler.run()?` 持续调度，直到没有活动任务。
3. 用 `scheduler.result(id)?` 获取整数结果，或用 `scheduler.cancel(id)?` 取消活动任务。已完成和已取消的任务仍占用槽位。没有活动任务时可用 `scheduler.reset()?` 释放槽位，所有旧 ID 随之失效。

用 `await yield_now()` 让出本轮执行机会，用 `await delay(ms)` 休眠。`readable(fd, ms)` 和 `writable(fd, ms)` 借用套接字直到任务恢复或取消，期间应保持套接字打开并使用非阻塞 I/O。超时从挂起时算起。用 `task.events` 检查事件循环的各标志位，包括超时（8）。执行 `await join_task(id)` 后，先检查 `task.events` 是否为 4（目标任务已取消），再读取 `task.joined` 中的结果。如果循环等待导致所有活动任务都在等待其他任务结束，调度器报告错误码 4。

### HTTP

[std.http](src/http.cf) 解析 HTTP/1.1 请求并构造带长度的响应。请求行和头部共限 16 KiB，正文限 1 MiB。要求 CRLF、以 `/` 开头的请求目标和唯一有效的 Host。正文按字节计数。拒绝重复 Content-Length、Transfer-Encoding 及非法控制字符。HTTP/1.1 默认允许复用。所有 `Connection` 字段按逗号分隔，忽略大小写，空项或非法项返回 400。`close` 或 `upgrade` 选项、独立的 `Upgrade` 头均禁止复用。该解析器拒绝分块请求正文。

| 调用 | 结果 |
|---|---|
| `expected_size(&bytes)?` | 头部未收齐返回 -1，否则给出整个请求所需的字节数 |
| `request_size(&bytes)?` | 消息未收齐返回 -1，否则给出第一个完整请求的长度 |
| `parse_request(&bytes)?` | 只接受一个完整请求，返回 `method`、`target`、原始 `body` 和 `keep_alive` |
| `response_for(status, content_type, &body, keep_alive)?` | 仅在请求与服务端都允许复用时选 `keep-alive`，否则选 `close` |
| `response(status, content_type, &body)?` | 返回含长度和 `Connection: close` 的响应，支持 200、400、404、405、413、431、500 |

[cfserver](../../apps/cfserver/README.zh-CN.md) 是本机回环 HTTP 示例，展示如何限制接收时间、拼接分片并处理二进制正文。它只提供明文 HTTP，不提供 WebSocket 端点。[阻塞 TCP 测试](tests/test_net.cf)和 `tests/test_net_async.cf` 需要允许本机回环连接。后者覆盖写入背压、连接被拒和发送端关闭后读完缓冲数据等情况。[HTTP 测试](tests/test_http.cf) 无需联网。运行命令见[定向测试](#定向测试)。

在 Linux 上，异步网络测试先将测试进程的文件描述符软限制临时降为零，检查第一次空轮询，再恢复原限制并打开套接字。

### HTTP 客户端

[std.http_client](src/http_client.cf) 每条连接同步发送一个 HTTP/1.1 请求。传入不带括号的 IPv4 或 IPv6 地址和以 `/` 开头的请求目标。下列接口直连 IP，不查询 DNS。IPv6 作用域仅用于本机连接，例如连接 `fe80::1%3` 的 8080 端口时发送 `Host: [fe80::1]:8080`。`build_request` 拒绝带作用域的 `Host`。客户端不跟随重定向。连接、写入和读取共用一个 `timeout_ms`（1 至 2,147,483,647 毫秒）。

| 调用 | 请求 |
|---|---|
| `http_get(ip, port, target, timeout_ms)?` | 无正文的 GET |
| `http_post(ip, port, target, content_type, &body, timeout_ms)?` | 带媒体类型和正文字节数的 POST |
| `http_request(method, ip, port, target, headers, &body, timeout_ms)?` | 用 `HttpHeaders.new()` 和 `headers.add(name, value)?` 为 GET 或 POST 添加自定义字段。`Host`、消息定界和连接字段由客户端控制。 |

连续访问同一个服务时，可以让多个请求共用一个 [HttpPool](src/http_pool.cf)。

```coffee
from std.http_pool import HttpPool

let pool = HttpPool.new(8, 30000)?
let first = pool.get("127.0.0.1", 8080, "/health", 5000)?
let second = pool.post("127.0.0.1", 8080, "/echo", "text/plain", "hello", 5000)?
pool.clear()
```

`get`、`post` 和 `request` 的参数与上表对应函数相同。连接池串行处理 HTTP/1.1 请求，每组完全匹配的 IP 字面量和端口最多保留一条连接。不同客户端应各自持有连接池。容量可设为 1 至 256，空闲上限为 1 至 2,147,483,647 毫秒。每次请求时关闭过期连接，池满且没有匹配项时淘汰最久未使用的连接。`clear()` 关闭全部连接后仍可继续使用该池。池离开作用域时也会关闭连接。

只有完整接收且边界明确的响应才能复用连接。收到关闭或升级信号、靠 EOF 结束的正文，或遇到协议和读写错误时，客户端会关闭连接。客户端在发送前探测空闲连接，开始写入后不会自动重试。对端仍可能在探测后断开，调用方须处理错误。

### 统一管理 DNS、HTTP 和 HTTPS

每个调用方可以保留一个同步 [WebClient](src/web.cf)。构造参数依次是 HTTP 套接字容量、空闲毫秒数和 DNS 正向缓存槽数（1 至 4096）。下面的示例假设本机 DNS 能解析 `service.test`，且本机运行着 HTTP 服务。

```coffee
from std.web import WebClient
from std.dns import dns_a

let client = WebClient.new(8, 30000, 64)?
let local = client.get("127.0.0.1", 8080, "/health", 5000)?
let named = client.get_name("service.test", 80, "/health", dns_a, "127.0.0.1", 53, 5000)?
let data = client.download("https://example.org/", 1048576)?
client.clear()
```

`get` 和 `post` 与 `HttpPool` 的同名方法参数一致。按域名访问 HTTP 时，`get_name` 和 `request_name` 的参数分别与 `http_dns_get` 和 `http_dns_request` 一致。解析和请求共用同一截止时间。客户端先检查 DNS 缓存，只有原始 Host、目标地址、端口、记录类型和解析服务器全部匹配才会复用连接。只有建立 TCP 连接失败且尚未发送请求时，才能尝试下一个地址。

`download` 沿用 `std.https.download` 的响应上限、证书和主机名校验、系统解析器及平台超时设置。HTTPS 单独持有 libcurl 句柄或 WinHTTP 会话，由后端复用连接，后端缓存不受 HTTP 套接字容量限制。传输失败会释放会话，下次下载前检查会话是否已空闲过久。`clear()` 释放连接、会话和 DNS 缓存，保留配置。替换信任文件时应先清空或销毁客户端。

Linux 和 macOS 可用 `WebClient.with_ca(8, 30000, 64, &path)?` 将 libcurl 的 CA 文件设为 PEM 绝对路径，其他系统信任来源取决于 TLS 后端。Windows 使用系统信任库并拒绝此构造方法。Linux 静态程序若只需明文 HTTP，可直接使用 `HttpPool` 或 `std.http_dns`。

按域名请求时，从 [std.http_dns](src/http_dns.cf) 导入对应接口。`qtype` 选用 `std.dns` 的 `dns_a` 或 `dns_aaaa`。DNS 服务器 IP 和端口与 HTTP 端口分开传入。

| 调用 | 请求 |
|---|---|
| `http_dns_get(name, port, target, qtype, server, server_port, timeout_ms)?` | GET |
| `http_dns_post(name, port, target, content_type, &body, qtype, server, server_port, timeout_ms)?` | POST |
| `http_dns_request(method, name, port, target, headers, &body, qtype, server, server_port, timeout_ms)?` | 带自定义字段的 GET 或 POST |

`Host` 保留原域名的大小写和末尾的点，端口非 80 时追加端口。DNS 查询、TCP 连接尝试、写入和读取[共用一个截止时间](tests/test_http_dns.cf)（超时错误 408）。仅在 TCP 连接失败（错误 3）时按应答顺序尝试下一个地址。一旦开始写入就不会重发请求。

4xx 和 5xx 响应也通过 `HttpResponse.status` 判断。`headers.get(name)` 忽略大小写，返回首个匹配值。`body` 保存解码后的字节。客户端支持按 `Content-Length`、分块传输或正常 EOF 确定响应正文边界，拒绝长度冲突和协议切换（101）。请求和响应的正文各限 1 MiB，头部各限 16 KiB。临时响应和尾部字段计入响应头部上限。分块格式开销另限 64 KiB。

使用其他传输方式时，可调用 `build_request(method, host, target, headers, &body)?` 和 `parse_response(&bytes)?`。分段接收时，用 `HttpResponseParser.new()` 创建解析器，逐段调用 `parser.feed(&bytes)?`。仅在返回 `True` 或收到正常 EOF 后调用 `parser.finish()?`。

### 可选的 TLS 和 HTTPS

独立的 [TLS 包](../tls/README.zh-CN.md) 需要 Linux LP64 和系统 OpenSSL 3。从 [tls](../tls/src/tls.cf) 导入 `TlsStream`。先为已连接的阻塞式 `TcpStream` 设置单次收发超时，再交给 `TlsStream.client(take tcp, server_name, ca_file)?` 或 `TlsStream.server(take tcp, chain_file, key_file)?`。两端都要求 TLS 1.2 或更高版本。服务端使用 PEM 证书链和匹配的未加密 PEM 私钥，不认证客户端。用 `read(limit)?`、`write_all(&data)?` 和 `close()` 操作流。单次最多读取 16 KiB，空串表示收到 TLS `close_notify`。未收到该通知就遇到 TCP EOF 时报告错误码 24。

从 [https](../tls/src/https.cf) 导入 `https_get(ip, port, name, ca_file, target, timeout_ms)` 或 `https_request(method, ip, port, name, ca_file, target, headers, &body, timeout_ms)`。两者都返回 HTTP 客户端的 `HttpResponse`。HTTPS 在阻塞握手、写入和每次读取前，用剩余时间设置套接字超时。路由地址用于连接，`name` 用于生成 `Host` 和校验证书身份。TLS 和 HTTPS 客户端都验证证书链。传入 ASCII 域名时发送 SNI 并校验 DNS SAN，传入 IPv4 地址时校验 IP SAN，不发送 SNI。`ca_file` 为空串时使用 OpenSSL 默认信任路径，指定 PEM 文件时只信任该文件中的证书。

### WebSocket 服务端

[std.websocket](src/websocket.cf) 在阻塞式 TCP 上处理 WebSocket 版本 13。先设置超时，再调用 `WebSocket.accept(take stream)?`。如果 HTTP 处理程序已预读数据，调用 `WebSocket.upgrade(take stream, take buffered)?`，传入从 `GET` 开始的全部字节，包括后续帧。应用应在升级前检查路径、`Origin` 和凭据。模块不协商子协议或扩展，也不提供 WSS 或客户端握手。

- `socket.receive()?` 返回含 `opcode`、`fin` 和 `payload` 的 `WsFrame`。它重组文本和二进制消息，跨文本分片校验 UTF-8，单独返回控制帧。返回事件前已应答 Ping 并处理对端的 Close。
- 用 `send_text(&text)?`、`send_binary(&data)?` 或 `send(opcode, fin, &payload)?` 发送数据。每条消息限 1 MiB。`ping(&data)?` 等控制帧不可分片，载荷限 125 字节。调用 `close(code, &reason)?` 后继续接收，直到收到对端的 Close。
- 手动处理时，`upgrade_response(&request)?` 只接受一个完整的无正文 GET。客户端帧未收齐时 `frame_size(&bytes, True)?` 返回 -1。给 `decode_frame(&frame, True)?` 传入恰好一个带掩码的帧，回复时用 `encode_frame(opcode, fin, &payload, "")?` 传入空掩码。

## 时间、环境和编码

| 模块 | 用法 |
|---|---|
| [std.time](src/time.cf) | `monotonic_ns()?` 读单调时钟，用两次读数的差计时。`unix_ms()?` 读自 1970 年 UTC 起的毫秒，系统对时可改变它。 |
| [std.env](src/env.cf) | `env_or("MODE", "dev")?` 在变量缺失时返回默认值，保留空值。名称不能为空或含 NUL、等号。Linux 读取进程启动环境，Windows 读取当前宽字符环境。 |
| [std.encoding](src/encoding.cf) | `hex_encode(&data)`、`base64_encode(&data)` 处理任意字节，包括 NUL。`hex_decode(&text)?`、`base64_decode(&text)?` 按长度、字符和填充检查输入。十六进制输出小写，Base64 使用标准字母表和规范填充。 |

## 导入与运行

从仓库根目录运行 `coffee2` 时，`from std import ...` 查找 `library/std/src/std.cf`，`from std.fs import ...` 查找同目录的 `fs.cf`，其他子模块同理。在别处运行时加 `-I <仓库>/library` 或 `-I <仓库>/library/std/src`。编译器按顺序优先查找各个 `-I`，最后尝试当前工作目录下的 `library/std/src`。入口旁的普通 `fs.cf` 不会替代 `std.fs`。

- 在文件顶层用一行导入所需名字，例如 `from std import println as line, eprintln`。绑定只在当前文件生效。使用 `from std.numbers import *` 可直接调用 `format_int(42)`。使用 `import std.strings as strings` 则通过 `strings.trim(&text)` 访问函数。
- 未绑定的直接调用 `print("hello")` 会自动引入标准库的 `print`。同名声明和显式绑定优先。单独引用函数值、调用 `println` 等都需要显式导入。
- `from ... import ... of c` 专用于 C 导入，如 `from libc import exit of c`。在 tea 项目中用 `[build]` 或 `[test]` 的 `include` 配置查找目录。详见[模块导入规则](../../SYNTAX.zh-CN.md#模块导入)。

可直接编译[配置示例](examples/config.cf)，它读取当前目录的 `config.json`，接受 `{"host":"coffee","port":4096}`，失败时打印错误并使用 `localhost:8080`。

下面的变体读取嵌套对象。输入 `{"server":{"host":"localhost","port":8080}}` 时输出 `localhost:8080`。文件在离开 `with` 时关闭，返回的字符串可继续用于解码。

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

## 文件和输入输出

### 读取

`from std.fs import File` 提供只读文件。以下接口按描述符的所有权选择。

| 接口 | 读取和关闭行为 |
| --- | --- |
| `File.open(path: str) -> File raises Error`、`file.read() -> str raises Error` | 文件对象独占描述符。`read(self)` 从当前位置读到 EOF，偏移随读取推进，文件未变化时再次读取返回空串。析构只尝试关闭一次，忽略关闭错误，保留原读取错误。不要手动关闭 `file.fd`。 |
| `std.fs` 的 `read_file(&path) -> str raises Error` | 一次打开、读取并关闭。读取失败时将路径补入原错误的 `note` 并重新抛出。读取成功但关闭失败时报告 `IoCode.Close`。 |
| [`std.fs.file_size(&path)`](file-size.md) | 通过元数据查询普通文件的逻辑字节数。类型不支持或查询失败时返回 -1。限制读取量仍需在读取时检查。 |
| [`std.fs.file_metadata(&path)`](file-metadata.md) | 一次查询取得普通文件的字节数和修改时间（Unix 毫秒），失败时抛出 `Error`。 |
| [`std.fs.file_modified_ms(&path)`](file-modified.md) | 读取普通文件的最后修改时间，返回 Unix 毫秒时间戳。 |
| [`std.fs.copy_file(&source, &destination)`](copy-file.md) | 用 64 KiB 缓冲区复制普通文件。已存在的目标不会被截断。写入失败可能留下不完整的新文件。 |
| `std.fs` 的 `read_file_limited(&path, limit)` 和 `std.io` 的 `read_all_fd_limited(fd, limit)` | 最多接受 `limit` 字节。超限只多读一个字节并抛出 `IoCode.TooLarge`。负上限在读取前报告 `IoCode.Read`。文件接口关闭文件，描述符接口保留调用方的描述符。流恰好达到上限时仍需等待 EOF 或下一个字节。参见[边界测试](tests/test_read_limit.cf)。 |
| `std.io` 的 `read_all_fd(fd)`、`read_stdin()` | 均为 `-> str raises Error`。从给定描述符或标准输入读到 EOF，无论成功失败都由调用方保留描述符。 |

以上读取都返回独立字符串，空文件返回空串，失败时丢弃部分结果。输入需要能完整放入内存。

### 流式逐行读取

大文件和管道可用 `std.fs.LineReader`。下面的函数每次读取一行，保留空行，遇到超长行时向调用方传播错误。

```coffee
from std.fs import File, LineReader
from std import println

def read_log(path: str) -> void raises Error:
    with File.open(path)? as file:
        let lines = LineReader.from_fd(file.fd, 65536)?
        while lines.next()?:
            println(f"{lines.number} {lines.text()}")
```

- `LineReader.from_fd(fd, limit)` 用 8 KiB 缓冲区预读。描述符仍归调用方所有，读取期间应保持打开并避免交错读取。提前丢弃读取器会丢失已预读但尚未处理的字节。标准输入用 `fd = 0`。
- `next()` 读到一行返回 `True`，到达末尾返回 `False`。`number` 从 1 开始计数，`text()` 返回独立字符串。换行规则与 [split_lines](#按行读取与字符串映射) 一致，LF 和 CRLF 不计入字节上限。单独的 CR 属于内容。
- `limit` 为 0 时只接受空行。负数上限和读失败报告 `IoCode.Read`，读失败后读取器停止。超过上限时，读取器跳过整行、递增行号并抛出 `IoCode.LineTooLong`，捕获后可以继续调用 `next()`。

从仓库根目录运行 [JSONL 筛选示例](examples/jsonl_filter.cf)。示例默认只输出 `keep` 为布尔值 `true` 的行，下面的输出为 `2 {"keep":true,"id":7}`。

```sh
mkdir -p target
coffee2 library/std/examples/jsonl_filter.cf -j 1 --static -o target/jsonl-filter
printf '%s\n' '{"keep":false}' '{"keep":true,"id":7}' | target/jsonl-filter
printf '%s\n' '{"有效":true,"id":3}' | target/jsonl-filter --field 有效
printf '%s\n' '{"价":-150e-2}' '{"价":"-1.5"}' | target/jsonl-filter --field 价 --equals -1.5
printf '%s\n' '{"state":"ok"}' | target/jsonl-filter --field state --equals '"ok"'
target/jsonl-filter --help
```

`--field NAME` 选择顶层字段，`--equals JSON` 按[标量类型和值](JSON.md#标量比较)比较。第三条管道仅输出数字所在的第一行。字符串值需保留 JSON 双引号。省略 `--equals` 时，所选字段必须是布尔值。参数错误返回 64。示例将缺字段、格式错误和超过 65,536 字节的行报告到标准错误，随后继续处理。仅有坏行时退出 0，读取失败退出 2。`write_line_fd` 报告输出失败时，示例打印行号并退出 3。

### 写入与追加

一次写完时用 `std.fs` 的 `write_file(&path, &data)`（截断或创建）或 `append_file(&path, &data)`（追加或创建）。两者均为 `-> void raises Error`，只关闭一次。写入和关闭同时失败时保留写入错误。

分次写入时用 `FileWriter` 独占一个只写描述符。下面的函数把两段数据用一个零字节隔开，在返回前检查关闭结果。

```coffee
from std.fs import FileWriter

def write_parts(path: str, first: &str, second: &str) -> void raises Error:
    with FileWriter.create(path)? as writer:
        writer.write(first)?
        writer.write("\0")?
        writer.write(second)?
        writer.close()?
```

- [`std.fs.create_dir_all(&path)`](create-dir.md) 逐级创建缺失的目录，目标已是目录时也返回 `True`。不调用外部程序。
- [`std.fs.create_dir(&path)`](create-dir.md) 在 Linux、Windows、macOS 和 FreeBSD 直接创建一级目录。仅本次成功创建才返回 `True`，父目录须存在。
- [`std.fs.remove_dir(&path)`](create-dir.md) 在上述四个平台仅删除空目录，不递归处理子项。
- [`std.fs.rename_path(&source, &destination)`](rename-path.md) 重命名文件或目录，可以替换已有文件。
- [路径类型查询](tests/test_path_kind.cf) `std.fs.path_kind(path: &str)` 无需 shell。普通文件、目录和其他类型分别返回 `PathKind.Regular`、`Directory` 和 `Other`。空路径、内嵌 NUL 或查询失败返回 `Unknown`。`is_file(path)` 和 `is_dir(path)` 遇到 Other 或 Unknown 均返回假。POSIX 跟随符号链接。Windows 按条目自身的目录属性判断，包括重解析点，仅适用于普通文件系统路径，不含设备名。内置 PE 链接器可直接解析 Kernel32 的 `GetFileAttributesW`。Linux 直接调用 `statx`，系统无法提供时返回 `Unknown`。
- `FileWriter.create(path: str)` 在打开时截断已有文件。改用 `FileWriter.append(path: str)` 可保留原内容，每次底层写入都追加到当时的文件末尾。两者均为 `-> FileWriter raises Error`，文件不存在时创建。文件接口拒绝含 NUL 的路径，Linux、macOS 和 FreeBSD 新文件权限为 0666 再应用 umask。Windows 使用 UTF-16 路径、二进制模式和不可继承的文件描述符，区分追加、截断和独占创建。
- `writer.write(data: &str) -> void raises Error` 借用数据，按字节长度写入，保留 NUL。空串可写。遇到短写会继续写剩余字节，出错或无进展时报告 `IoCode.Write`。文件可能已写入部分数据，重试整个参数可能产生重复内容。
- `writer.close() -> void raises Error` 需要可写借用。首次调用即使报告 `IoCode.Close` 也会将资源标为已关闭。再次关闭无操作，之后写入任何数据（包括空串）都报告 `IoCode.Write`。不要手动关闭或改写 `writer.fd`。
- 正常离开 `with`、提前返回或传播错误时，析构只关闭仍打开的描述符，忽略关闭错误，保留正在传播的错误。需要检查关闭结果时，在成功路径上显式调用 `writer.close()?`。关闭成功不保证数据已落盘，分次写入也不保证整体原子性。

### 描述符与错误

- `std.io` 的 `write_all_fd(fd, &text)` 处理短写并返回是否写完。描述符由调用方关闭。读写遇到底层错误即失败，不区分 errno，不保证原子替换或落盘。
- `std.io` 的 `write_line_fd(fd: int, text: str) -> void raises Error` 借用字符串，先写原文，再写一个 LF，无需为换行复制全文。保留 NUL 和原有换行，空串也输出一个 LF。任一步写失败都会抛出 `IoCode.Write`，描述符仍由调用方持有。出错时可能已写入前缀，多方同时写同一描述符时不保证行完整。
- `std` 的 `print`、`println` 写标准输出，`eprint`、`eprintln` 写标准错误。`std.io` 的 `write_fd(fd, text)` 写指定描述符。这些函数按完整字节长度输出，忽略写错误。可用 `from std import exit` 导入 `exit(code)` 退出程序。

用 `from std.io import IoCode` 引入错误分类。`err.code` 对应 `int(IoCode.Open)`（1）、`int(IoCode.Read)`（2）、`int(IoCode.Write)`（3）、`int(IoCode.Close)`（4）、`int(IoCode.LineTooLong)`（5）或 `int(IoCode.TooLarge)`（6）。`err.note` 给出操作和路径或描述符。路径含 NUL 或写入资源已关闭时只报告原因。

## JSON 对象与数组

`Json.parse<Config>(text)` 由 `coffee2` 驱动生成解码函数。只需导入 `Json`，也可用 `from std.json import Json as Codec` 后调用 `Codec.parse<Config>(text)`。指定一个显式目标类型和一个文本实参。实参只求值一次，字段按声明顺序读取，失败时抛出读取器的原始 `Error`。

- 支持有字段的顶层普通类、具体泛型类和数组作为根、字段或数组元素。字段和元素还可为 `str`、`int`、`float` 或 `bool`。字段和数组元素支持 `i8`、`u8`、`i16`、`u16`、`i32`、`u32`。解码器先用 `int` 读取并检查范围，越界时报告 `JsonCode.Range` 和字段名或下标。参见[传感器示例](examples/sensor_preview.cf)。例如 `Json.parse<buf<Endpoint>>(text)?` 读取端点列表，`Json.parse<[int; 2]>(text)?` 要求恰好两个整数。定长数组长度须为正十进制整数字面量，长度和存储字节数须能用有符号 64 位整数表示。借用切片 `[T]` 不能持有结果。
- 递归模型的每个环都须经过变长数组。例如 `Tree<T>` 的 `children: buf<Tree<T>>` 用 `[]` 表示叶子。必填对象或定长数组单独形成的环、无限增长的泛型实例化均被拒绝。不能解码空类、带析构方法的类、继承、接口、紧凑类、引用、枚举、用户类型别名或定宽数值。
- 读取单个字段可从 `std.json` 导入 `json_field_str`、`json_field_int`、`json_field_float`、`json_field_bool`、`json_field_object` 或 `json_field_array`。它们借用文本和键，只查询直接成员。容器读取器返回独立的 JSON 原文。用 `let items = json_array(&text, -1)?` 建立数组索引，再用 `items.item_str(0)?` 等方法按下标读取。
- 每次查询都校验整个对象，读取长度为 N 的对象的 K 个字段需 O(K × N) 时间。所需字段必须存在且唯一，不能为 `null`。额外字段只校验语法，允许数组和 `null`。容器深度上限为 128，根对象计为第 1 层。
- 无转义的键通过 UTF-8 校验后直接按原文字节比较，无需为每个键创建临时字符串。含转义的键按解码后的字节比较。返回的字符串始终拥有独立存储。
- 从 `std.json` 导入 `JsonCode` 后可用 `err.code == int(JsonCode.Missing)` 判断缺键。其他分类为 `Syntax`、`Type`、`Range`、`Depth`、`Duplicate`。嵌套错误的字节偏移相对于当前对象。详见[字段读取与数值限制](JSON.md)和[编译器生成规则](../../coffee/driver/JSON_DECODE.md)。

## 借用、转移与清理

- 普通类参数 `x: T`、方法的 `self` 和共享引用 `&T` 都只读。通过它们不能写字段、修改缓冲区元素或调用 `mut self` 方法。修改接收者要声明 `mut self`，修改参数用 `mut x: T`。同一次调用不能同时共享和可写借用同一对象。
- 对 `mut x: T` 形参可直接传可写位置，或显式传 `&mut value`，如 `parse_int(&text, value)` 和 `parse_int(&text, &mut value)`。显式可变引用类型写为 `&mut T`。`mut s: str` 可用 `s = "new"` 或 `s += "!"` 重绑字符串，`r: &mut str` 则用 `*r = "new"`。字符串字节不能按下标改写。
- 借用保留调用方的所有权。不能对借入的对象执行 `del`、将它交给 `take` 参数或直接返回它的所有权。`take x: T` 接收所有权，调用后原值不可再用。需要保留可复制的原值时传入 `clone x`。
- 普通类和泛型类可定义 `def __drop__(self) -> void`。该方法不能带泛型参数，除接收者外无参数，不能抛错或手动调用。有析构方法的资源及包含它的聚合都不能 `clone`。普通局部资源可用 `del` 提前释放。正常离开作用域、提前返回或传播错误时，仍持有的资源按逆序清理。
- `with ... as file` 将资源的生命周期限定在块内。可以借用它、返回 `file.read()?` 得到的独立字符串，但不能返回 `file` 或把它传给 `take` 参数。参见[资源契约测试](../../coffee/ir/tests/test_resource_contract.cf)。

## 错误处理

`raises E`、`except E as err` 和 `@catch` 处理函数的错误参数都只接受声明类型及其子类。调用按被调用函数声明的错误类型检查。例如 `File.open` 和 `Json.parse` 都声明 `raises Error`，需要用 `Error` 接收，不能只接收某个子类。不同模块的错误码可能重合，需区分来源时分开处理。

每次只检查最近的一处处理器。类型不匹配会编译失败，不会继续寻找外层处理器。`try` 内可直接调用，写了 `?` 也不会跳过最近的处理器。`@catch(handler)` 的处理函数接收一个错误，不能抛错，返回类型须与被装饰函数相同。没有本地处理器时，在函数上声明兼容的 `raises E` 并在调用后写 `?` 向上传播。`main` 可以直接 `raise`，不能声明 `raises` 或用 `?` 向外传播。

下面的 `number.cf` 读取文件中的十进制整数。`load_number` 传播文件错误，解析失败时主动抛错。`main` 在同一处处理参数、文件和解析错误。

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

## 字符串与集合

字符串按字节处理，保留内嵌 NUL。下标和区间端点都按字节计数，切片可能截断 UTF-8 字符。使用 `bytes_equal` 比较二进制内容。向返回类实例的函数传递局部字符串时，显式写 `&name`，例如 `split(&text, ",")`。

| 模块 | API | 约定 |
| --- | --- | --- |
| `std.strings` | `str_slice(s, lo, hi)`、`trim(s)` | 切片复制半开区间，范围无效返回空串。trim 去掉两端的空格和字节 9–13。 |
| `std.strings` | `ascii_lower`、`ascii_upper`、`eq_ignore_ascii_case` | 只转换或忽略 ASCII 字母的大小写。 |
| `std.strings` | `rfind`、`strip_prefix`、`strip_suffix` | 返回最后一个匹配的字节偏移或 -1，或移除一次匹配的前后缀。 |
| `std.strings` | `find(s, part)`、`find_from(s, part, start)`、`contains`、`starts_with`、`ends_with`、`bytes_equal` | `find` 和 `find_from` 未找到或起点无效时返回 -1，其余函数返回布尔值。空串匹配任意有效起点，包括末尾。 |
| `std.strings` | `split(s, sep)`、`join(&fields, sep)`、`replace(s, old, replacement)` | 从左到右匹配，保留首尾和连续分隔符产生的空字段。空分隔符返回单元素集合，空 old 保持原文。 |
| `std.strings` | `StringBuilder.new()`、`append`、`append_byte`、`append_int`、`build`、`length`、`clear` | append 借用字符串，字节超出 0–255 返回 False。build 生成独立字符串，clear 保留容量。 |
| `std.mem` | `IntBuf.new()`、`StrBuf.new()`、`push`、`get`、`pop`、`length`、`clear` | 越界读取或空集合弹出分别返回 0、空串。需要区分时先检查长度。IntBuf 另有 `set(i, x)`，越界返回 False。 |

`StrBuf.push` 通过 `take s: str` 接收字符串所有权，要保留原值用 `words.push(clone text)`。get 和 pop 返回独立字符串。集合和构建器用 `clone` 深复制，`take` 转移。通过方法操作，勿单独改写内部缓冲区和长度。

## 工具开发

- `std.numbers` 的 [`parse_int_radix(&s, base, value)`](tests/test_radix.cf) 支持 2 到 36 进制，正负号可选，ASCII 字母不分大小写，越界或非法时保留原值。不自动剥离前缀，十六进制 `0B1` 表示 177，`0xB1` 解析失败。
- `std.numbers` 的 `parse_int(&s, &mut value)` 接受可选正负号和至少一位十进制数字。空白、非法字节和超出有符号 64 位范围均返回 False，保持 value 原值。读取 value 要另起一条语句。`format_int(n)` 和 `format_hex(n)` 分别输出十进制和小写十六进制，负数保留负号。
- `std.path` 的 `path_join(base, child)` 遇到绝对子路径时采用子路径。`basename` 和 `dirname` 忽略尾部斜杠，无父目录时 dirname 返回点号。`extension` 返回最后一段扩展名，不带点，单个前导点不算扩展名。用 `is_absolute` 判断是否以斜杠开头。`path_normalize` 合并斜杠并折叠 `.` 和 `..`，绝对路径止于根，相对路径保留无法消解的前导 `..`。空结果返回 `.` 或 `/`。这些操作都只分析字节，不解析符号链接。
- `file_stem(path)` 返回去掉最后一个扩展名和点号的文件名。例如 `src/a.tar.gz` 得到 `a.tar`，`a.` 得到 `a`，`.hidden`、`.` 和 `..` 保持原样。
- `relative_path(base, target)` 把 base 当目录，如 `relative_path("/a/b", "/a/c")` 得到 `../c`。两者根类型不同或 base 有更多无法消解的前导 `..` 时，返回规范化的 target，此时不能保证拼回 base 得到原目标。见[路径测试](tests/test_path.cf)。
- [`std.sha256`](src/sha256.cf) 的 `sha256(&data)` 返回 64 位小写十六进制字符串，计算全部输入字节，包括内嵌 NUL。见[边界和标准向量](tests/test_sha256.cf)。
- `std.args` 的 `read_args() -> StrBuf raises Error` 通过 Linux `/proc/self/cmdline` 或 Windows `CommandLineToArgvW` 读取参数，返回含程序名的 StrBuf，读取失败传播原错误。`parse_cmdline(&raw)` 按 NUL 分隔，保留空参数。
- `parse_options(&argv, ["--help"], ["--field"]) -> StrMap raises Error` 跳过程序名。第二个参数列出开关，第三个参数列出必须跟一个值的选项。用 `options.contains("--help")` 区分开关是否存在，用 `options.get_or("--field", "keep")` 取值或默认值。开关映射到空串，普通值保留原文。选项和值必须分开，值不能以 `-` 开头或仅含空白。未知参数、重复项、缺值和空值对应 `ArgCode.Unknown`、`Duplicate`、`MissingValue`、`EmptyValue`。见[参数测试](tests/test_args.cf)。
- `parse_options_signed(&argv, ["--help"], ["--field", "--equals"], ["--equals"])` 允许第四个列表中的选项接收以负号和数字开头的值。数值合法性仍由调用方判断。

### 执行子进程

```coffee
from std.process import Command

def check_project() -> int raises Error:
    let cmd = Command.new("tea")
    cmd.arg("check")
    return cmd.run()?
```

[Command](src/process.cf) 在 Windows 上使用 `CreateProcessW`，直接启动可执行程序，保留空参数和引号，关闭线程与进程句柄。启动失败返回 127。Linux 通过 `fork` 和 `execve` 同步执行程序，继承标准描述符和 `/proc/self/environ` 中的启动环境。名称含斜杠时直接使用该路径，否则按 `PATH` 搜索。每次 `arg` 添加一个完整参数，空串、空格、引号和中文原样传递，没有 shell 展开。程序名为空、参数含 NUL 或无法启动、等待子进程等情况会抛出 `Error`。子进程找不到可执行程序或执行失败时返回 127，被信号终止时返回 128 加信号编号。见[参数与退出码测试](tests/test_process.cf)。

## 定向测试

在 `library/std` 目录使用与源码匹配的 `coffee2` 和 `tea`。第一条命令运行 TCP 回环与 HTTP 测试，其余按需选择。自动生成的模型解码用例见[驱动测试](../../coffee/driver/JSON_DECODE.md#相关测试)。

```sh
tea test -j 1 tests/test_net.cf tests/test_net_async.cf tests/test_reactor.cf tests/test_http.cf
tea test -j 1 -I src tests/test_file.cf tests/test_fs.cf tests/test_file_writer*.cf tests/test_io.cf
tea test -j 1 -I src tests/test_json*.cf tests/test_filter.cf
tea test -j 1 tests/test_path.cf tests/test_process.cf tests/test_sha256.cf
```

写入测试在 Linux 上通过 `/dev/full` 触发写入错误。短写测试读取 `/proc/self/exe` 选择 x86-64、AArch64 或 RV64 的系统调用号，向非阻塞管道写入超过容量的数据，核对错误码和实际写入的前缀。

## 按行读取与字符串映射

`from std.strings import split_lines` 可将 `&str` 拆成独立的 `StrBuf`。
`from std.fs import read_lines` 提供 `read_lines(path: &str) -> StrBuf raises Error`，
先用 `read_file` 读取整个文件，保留原始打开、读取或关闭错误，再按同一规则拆分。

- LF 和 CRLF 结束一行，单独的 CR 属于内容。保留行内空白、空行和 NUL。
- 空输入得到 0 行，`"\n"` 得到 1 个空行，`"a\n\n"` 得到 `"a"` 和 `""`。
  末行可以没有换行符。内存需同时容纳原文和拆出的行。

`from std.maps import StrMap` 提供按字节比较的字符串哈希表。
键和值均允许空串、中文及内嵌 NUL。写入时复制键和值，读取时返回独立字符串。
下例可放在函数体内。

```coffee
let options = StrMap.new()
options.put("port", "8080")
let previous = options.get("port")
let inserted = options.put("port", "4096")
let host = options.get_or("host", "localhost")
```

此时 `previous` 为 `"8080"`，`inserted` 为 `False`，`host` 为 `"localhost"`。

| 方法 | 行为 |
| --- | --- |
| `entries()` | 返回独立的 `buf<StrEntry>` 键值快照，顺序未指定。 |
| `get_or_insert(key, fallback)`、`pop_or(key, fallback)` | 前者在键缺失时插入默认值，后者在命中时取出并移除。空值算命中。 |
| `StrMap.new()`、`length()`、`clear()` | 创建空表、返回有效键数、清空并释放旧表。 |
| `put(key: &str, value: &str) -> bool` | 插入新键返回 True，覆盖已有值返回 False。 |
| `contains(key: &str) -> bool`、`remove(key: &str) -> bool` | 检查键是否存在，或删除键并返回删除前是否存在。 |
| `get(key: &str) -> str`、`get_or(key: &str, fallback: &str) -> str` | 缺键时分别返回空串或指定默认值。已存空串不会触发默认值。 |
| `keys() -> StrBuf` | 返回独立键列表，遍历顺序未指定。 |

实现使用 32 位 FNV-1a 和线性探测，冲突集中时查找可能退化为线性扫描。
请通过方法操作，勿改写内部字段。见[配置读取示例](../../coffee/tea/examples/local/settings/src/settings.cf)
与[本地项目运行说明](../../coffee/tea/README.md#run-the-example)。
在 `library/std` 运行 `tea test -j 1 tests/test_maps.cf tests/test_lines.cf` 可验收新增接口。
