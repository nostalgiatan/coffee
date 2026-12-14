# cfserver

用 Coffee 的 `std.net` 和 `std.http` 实现的本地 HTTP/1.1 示例。只绑定 IPv4 回环地址 `127.0.0.1`，按连接先后顺序处理请求。

## 构建与测试

在 `apps/cfserver/` 下运行，确保 `tea` 和 `coffee2` 已在 `PATH` 中。[coffee.toml](coffee.toml) 引用仓库内的标准库。

```sh
tea fmt --check src/main.cf src/server.cf tests/test_server.cf
tea check -j 1
tea test -j 1 tests/test_server.cf
tea build -j 1
target/build/cfserver --help
```

测试直接向请求缓冲区传入字节，不打开套接字。覆盖参数、分片、提前 EOF、同一批数据中的多个请求、二进制回显和大小边界。

在 Linux 上可以从项目目录用 Bash 验证实际的回环连接。端口由系统分配，脚本分别检查健康响应、含 NUL 和 Ctrl-Z 的回显和重复长度头的错误响应。第二条命令用于测试已构建的 Windows 工具包，要求 Wine 能创建项目内的测试环境。

```bash
tools/loopback.sh target target/build/cfserver
WINEPREFIX="$PWD/target/wine" tools/loopback.sh target wine ../../target/win64/cfserver.exe
```

## 用法

```text
cfserver [--port PORT] [--once] [--help]
```

默认端口为 `8080`。`--port` 接受十进制整数 0 到 65535，传入 `0` 时由系统分配可用端口。绑定成功后，标准输出第一行给出实际地址，例如 `Listening on http://127.0.0.1:49152`。`--once` 在处理第一个连接后退出，`--help` 打印帮助并退出。

| 方法和目标 | 成功响应正文 |
| --- | --- |
| `GET /health` | `ok` 加换行 |
| `GET /` | `cfserver` 加换行 |
| `POST /echo` | 请求正文的原始字节，类型为 `application/octet-stream` |

目标按原文匹配。未知目标返回 404，已知目标的方法不匹配返回 405。每个连接只处理首个请求，回复后关闭，忽略已读入的后续请求。

请求头上限为 16 KiB，正文上限为 1 MiB，超限分别返回 431 和 413。发送正文时用 `Content-Length` 指明字节数。请求头结束后一次分配请求存储空间，分片正文直接写入对应位置。格式错误或请求未齐就读到 EOF 时返回 400。

接收请求共用 5 秒预算，写回复前将套接字超时设为 5 秒。连接发生读写错误或超时时，记录错误并关闭连接，继续接受下一条连接。正常退出返回 0，参数错误返回 64，启动失败、接受连接失败或 `--once` 下的连接读写失败返回 1。
