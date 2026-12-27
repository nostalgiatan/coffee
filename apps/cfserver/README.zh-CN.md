# cfserver

[English](README.md) · 简体中文

cfserver 用 `std.net` 和 `std.http` 提供本地 HTTP/1.1 测试服务。它只监听 IPv4 回环地址 `127.0.0.1`，用 [std.reactor](../../library/std/src/reactor.cf) 驱动单线程非阻塞事件循环，同时处理至多 32 个连接。只供本地测试，未提供 TLS。

## 构建与测试

在 `apps/cfserver/` 下运行，确保 `tea` 和 `coffee2` 已在 `PATH` 中。[coffee.toml](coffee.toml) 引用仓库内的标准库。

```sh
tea fmt --check src/*.cf tests/*.cf
tea check -j 1
tea test -j 1
tea build -j 1
target/build/cfserver --help
```

测试直接向请求缓冲区传入字节，不打开套接字。覆盖参数、分片、提前 EOF、同一批数据中的多个请求、二进制回显和大小边界。

在 Linux 上可以从项目目录用 Bash 验证实际的回环连接。端口由系统分配，脚本分别检查健康响应、含 NUL 和 Ctrl-Z 的回显和重复长度头的错误响应。并发脚本还检查暂停发送的客户端、完整占用 32 个连接后反序完成、断开复用、1 MiB 回显和超时恢复。最后两条命令用于已构建的 Windows 工具包。

```bash
tools/loopback.sh target target/build/cfserver
tools/concurrent.sh target target/build/cfserver
WINEPREFIX="$PWD/target/wine" tools/loopback.sh target wine ../../target/win64/cfserver.exe
WINEPREFIX="$PWD/target/wine" tools/concurrent.sh target wine ../../target/win64/cfserver.exe
```

## 用法

```text
cfserver [--port PORT] [--once] [--help]
```

默认端口为 `8080`。`--port` 接受十进制整数 0 到 65535，传入 `0` 时由系统分配可用端口。绑定成功后，标准输出第一行给出实际地址，例如 `Listening on http://127.0.0.1:49152`。`--once` 只处理一个请求就关闭连接并退出，`--help` 打印帮助并退出。

| 方法和目标 | 成功响应正文 |
| --- | --- |
| `GET /health` | `ok` 加换行 |
| `GET /` | `cfserver` 加换行 |
| `POST /echo` | 请求正文的原始字节，类型为 `application/octet-stream` |

目标按原文匹配。未知目标返回 404，已知目标的方法不匹配返回 405。HTTP/1.1 默认复用连接，每个连接最多处理 100 个请求。遇到 `Connection: close`、协议升级请求或格式错误时回复后关闭。需要读到 EOF 的客户端应发送 `Connection: close`。

多条请求同时到达时，服务端用偏移量标记 8 KiB 读取块中尚未处理的字节。每次只保留一条响应，写完后按顺序解析下一条。[压力客户端](tools/stress.cf) 先验证分片、流水线顺序及 100 次上限，再对每轮 32 个连接计时。Linux 下可运行 `tools/stress.sh 编译器所在目录 16`。

请求头上限为 16 KiB，正文上限为 1 MiB，超限分别返回 431 和 413。发送正文时用 `Content-Length` 指明字节数。请求头结束后一次分配请求存储空间，分片正文直接写入对应位置。格式错误或请求未齐就读到 EOF 时返回 400。

每个请求的接收和发送各限时 5 秒。上一条响应发送完成后开始计时，分片不会延长期限。空闲超时静默关闭。每轮对每个就绪连接至多读写一次。满载时暂停接受新连接，由操作系统维护等待队列。读写出错或传输中途超时时，记录错误并关闭连接，继续接受下一条连接。正常退出返回 0，参数错误返回 64，启动失败、接受连接失败或 `--once` 下的连接读写失败返回 1。
