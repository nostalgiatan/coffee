# Coffee 标准库

使用 `coffee2` 时加 `-I library/std/src`。在 tea 项目中可将该目录加入 `[build] include` 或 `[test] include`。按模块导入需要的名字。

下面的程序读取命令行给出的文件，把首尾 ASCII 空白去掉后按十进制整数解析。

```coffee
use read_args in args
use read_file in fs
use trim in strings
use parse_int in numbers
use println, eprintln in std

def main() -> int:
    let argv = read_args()
    if argv.length() != 2:
        eprintln("usage: number FILE")
        return 2
    let path = argv.get(1)
    let input = read_file(&path)
    if not input.ok:
        eprintln("cannot read file")
        return 1
    let text = trim(&input.data)
    let value = 0
    if not parse_int(&text, mut value):
        eprintln("invalid integer")
        return 1
    println(f"{value}")
    return 0
```

## 字符串与集合

字符串按字节处理，保留内嵌 NUL。下标和区间端点都按字节计数，切片可能截断 UTF-8 字符。使用 `bytes_equal` 比较二进制内容。传递局部字符串给返回类的函数时显式写 `&name`，例如 `split(&text, ",")`。

| 模块 | API | 约定 |
| --- | --- | --- |
| `strings` | `str_slice(s, lo, hi)`、`trim(s)` | 切片复制半开区间，范围无效返回空串。trim 去掉两端的空格和字节 9–13。 |
| `strings` | `find(s, part)`、`find_from(s, part, start)`、`contains`、`starts_with`、`ends_with`、`bytes_equal` | 未找到或起点无效返回 -1。空串匹配任意有效起点，包括末尾。 |
| `strings` | `split(s, sep)`、`join(&fields, sep)`、`replace(s, old, replacement)` | 从左到右匹配，保留首尾和连续分隔符产生的空字段。空分隔符返回单元素集合，空 old 保持原文。 |
| `strings` | `StringBuilder::new()`、`append`、`append_byte`、`append_int`、`build`、`length`、`clear` | append 借用字符串，字节超出 0–255 返回 False。build 生成独立字符串，clear 保留容量。 |
| `mem` | `IntBuf::new()`、`StrBuf::new()`、`push`、`get`、`pop`、`length`、`clear` | 越界读取或空集合弹出分别返回 0、空串。需要区分时先检查长度。IntBuf 另有 `set(i, x)`，越界返回 False。 |

`StrBuf.push` 接收字符串所有权，要保留原值用 `words.push(clone text)`。get 和 pop 返回独立字符串。集合和构建器用 `clone` 深复制，`take` 转移。通过方法操作，勿单独改写内部缓冲区和长度。

## 文件和输入输出

- `fs` 的 `read_file(&path)`、`io` 的 `read_all_fd(fd)` 和 `read_stdin()` 读到 EOF，返回 `ReadResult`。成功时 `ok` 为 True，`data` 可以为空。失败时 `ok` 为 False，丢弃部分结果。输入需能完整放入内存。
- `fs` 的 `write_file(&path, &data)` 截断或创建，`append_file(&path, &data)` 追加或创建。均拒绝含 NUL 的路径。文件操作自行关闭描述符，写入或关闭失败返回 False，可能已写入部分数据。采用 Linux 打开标志，新文件权限为 0666 再应用 umask。
- `io` 的 `write_all_fd(fd, &text)` 处理短写并返回是否写完。描述符由调用方关闭。读写遇到底层错误即失败，不区分 errno，不保证原子替换或落盘。
- `std` 的 `print`、`println` 写标准输出，`eprint`、`eprintln` 写标准错误。`io` 的 `write_fd(fd, text)` 写指定描述符。这些函数按值接收字符串，按完整字节长度输出，忽略写错误。可用 `use exit in std` 导入 `exit(code)` 退出程序。

## 工具开发

- `numbers` 的 `parse_int(&s, mut value)` 接受可选正负号和至少一位十进制数字。空白、非法字节和超出有符号 64 位范围均返回 False，保持 value 原值。读取 value 要另起一条语句。`format_int(n)` 和 `format_hex(n)` 分别输出十进制和小写十六进制，负数保留负号。
- `path` 的 `path_join(base, child)` 遇到绝对子路径时采用子路径。`basename` 和 `dirname` 忽略尾部斜杠，无父目录时 dirname 返回点号。`extension` 返回最后一段扩展名，不带点，单个前导点不算扩展名。只处理斜杠路径，不解析符号链接或折叠 `..`。
- `args` 的 `read_args()` 从 Linux `/proc/self/cmdline` 读取参数，返回含程序名的 StrBuf，读取失败返回空集合。`parse_cmdline(&raw)` 按 NUL 分隔，保留空参数。

## 定向验证

在仓库根目录将 `TMPDIR`、`TMP`、`TEMP` 设为已创建的 `target/parallel/lib` 的绝对路径。进入该目录后运行以下命令，tea 会把每个测试的程序、日志和状态写到各自的 `target/test/<测试名>/`。文件测试会在自己的运行目录创建和覆盖样本文件。

```text
../../v3/tea test -j 1 --compiler ../../v3/coffee2 -I ../../../library/std/src ../../../library/std/tests/test_*.cf
```

进入同一目录下的 `target/test/test_io/`，用测试程序检查重定向。第一条命令使用普通测试生成的三字节文件，第二条逐字节检查两路输出。

```text
./bin --streams < input.bin > stdout.bin 2> stderr.bin
./bin --check-streams
```

第 6 阶段在 Linux x86-64 用现有 v3 工具分批运行，8 个测试文件的退出码均为 0。覆盖集合扩容和所有权、全字节字符串、整数上下界、路径与实参、空文件与 1,048,579 字节文件往返、读写错误和描述符复用。两步重定向检查均返回 0，标准输出 5 字节，标准错误 9 字节。

上面的示例也通过了 `coffee2 -j 1 --verify` 编译。读取内容为 0 的文件时输出 0 并正常退出，非法整数和无法打开的路径均返回 1，缺少参数返回 2。

另用开发中的编译器生成对象，链接 AddressSanitizer 并启用泄漏检查。`test_strings` 在循环里比较格式化字符串时暴露了 130 次临时值泄漏。修复编译器的临时值释放后，该用例复测通过，8 个测试文件均未再报告泄漏。尚未对整套标准库做跨架构、强制短写或关闭失败注入测试。
