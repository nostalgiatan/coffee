# cfrules

[English](README.md) · 简体中文

cfrules 在 Linux 上监听 `127.0.0.1`，根据规则计算运费。服务运行期间，你可以调整免邮门槛，再查看生效的规则版本。

**仅使用可信的本地代码**。每次计算都在子进程中执行。子进程继承服务的权限，服务最多等待一秒。

## 调整免运费门槛

在 `apps/cfrules` 目录下，用同一个 Bash 会话执行以下命令。确保
`PATH` 中有 `tea`、`coffee2` 和 `curl`，且端口 18080 空闲。

```bash
tea build -j 1
coffee2 examples/standard.cf --emit-lib=runtime --verify -j 1 -o target/current.cflib
coffee2 examples/holiday.cf --emit-lib=runtime --verify -j 1 -o target/holiday.cflib
target/build/cfrules --rule target/current.cflib --port 18080 &
pid=$!
```

等服务打印 `Listening on http://127.0.0.1:18080`。
按[常规规则](examples/standard.cf)，商品小计 3000 分时运费为 500 分。
下面两次请求依次输出 `ok generation=1` 和 `500`。

```bash
base=http://127.0.0.1:18080
curl -q --noproxy '*' -fsS "$base/health"
curl -q --noproxy '*' -fsS --data-binary 3000 "$base/eval"
```

替换原路径下的文件，再向服务发送信号。

```bash
mv target/holiday.cflib target/current.cflib
kill -HUP "$pid"
```

等标准错误输出 `cfrules: loaded generation=2`。
[节日规则](examples/holiday.cf)把免运费门槛从 5000 分降至 2500 分。
相同的两次请求现在依次输出 `ok generation=2` 和 `0`。确认后停止服务。

```bash
curl -q --noproxy '*' -fsS "$base/health"
curl -q --noproxy '*' -fsS --data-binary 3000 "$base/eval"
kill -TERM "$pid"
wait "$pid"
```

## 规则加载与服务生命周期

在非空且不超过 1 MiB 的 Linux CFL2 文件中导出 `c def rule(x: int) -> int`。
[加载器](src/rules.cf)创建独立的 JIT 上下文，调用 `rule(0)` 探测规则。
正常返回任意整数即可通过。启动时必须有有效规则。收到 `SIGHUP` 后，
如果加载或探测失败，服务会记录原因并沿用当前代的规则。修复文件后
可再次发送信号。服务在两次连接之间处理信号。收到 `SIGINT` 或
`SIGTERM` 后，服务会在处理完当前连接后退出。

`--port` 的范围为 0–65535，默认值 0 表示自动选择空闲端口并打印地址。
`--max-requests` 的范围为 1–1,000,000，默认值为 10,000。每个已接受的
连接都计入上限，包括请求格式错误和超时的连接。`--help` 打印用法。

## HTTP/1.1

每个连接发送一个请求，并带上 `Host` 头。请求总长度上限为 4096 字节，
包含请求头，读取时限为两秒。响应正文为以换行符结尾的 UTF-8 纯文本。

| 请求 | 正文 | 成功响应 |
| --- | --- | --- |
| `GET /health` | 空 | `ok generation=N` |
| `POST /eval` | 一个十进制有符号 64 位整数，最多 20 字节，需带 `Content-Length` | 规则返回的十进制整数 |

数字前可带 `+` 或 `-`。不要加入空白字符或末尾换行符。非法输入返回 400。
未知目标（包括 `/reload`）返回 404，已知目标的方法错误返回 405。
请求过大返回 413，达到上限时请求头仍不完整返回 431，规则执行失败返回 500。

## 测试

```bash
tea test -j 1 tests/test_protocol.cf
tea test -j 1 tests/test_loopback.cf
```

[协议测试](tests/test_protocol.cf)覆盖分片和输入边界。
[回环测试](tests/test_loopback.cf)调用 `PATH` 中的 `coffee2`，验证重载失败时
保留原规则、连续 18 次成功重载、服务退出和连接数上限。
