# Coffee 标准库

## 导入与运行

从仓库根目录运行 `coffee2` 时，`from std import ...` 查找 `library/std/src/std.cf`，`from std.fs import ...` 查找同目录的 `fs.cf`，其他子模块同理。在别处运行时加 `-I <仓库>/library` 或 `-I <仓库>/library/std/src`。编译器按顺序优先查找各个 `-I`，最后尝试当前工作目录下的 `library/std/src`。入口旁的普通 `fs.cf` 不会替代 `std.fs`。

- 在文件顶层用一行导入所需名字，例如 `from std import println as line, eprintln`。绑定只在当前文件生效。`from ... import *`、括号列表和尾逗号均不支持。
- 未绑定的直接调用 `print("hello")` 会自动引入标准库的 `print`。同名声明和显式绑定优先。单独引用函数值、调用 `println` 等都需要显式导入。
- 仍可混用 `use File in fs` 等旧写法。此时把 `library/std/src` 本身加入 `-I`，在 tea 项目中可加入 `[build]` 或 `[test]` 的 `include`。详见[模块导入规则](../../coffee/driver/MODULES.md)。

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

`from std.fs import File` 提供只读文件。以下接口按描述符的所有权选择。

| 接口 | 读取和关闭行为 |
| --- | --- |
| `File.open(path: str) -> File raises Error`、`file.read() -> str raises Error` | 文件对象独占描述符。`read(self)` 从当前位置读到 EOF，偏移随读取推进，文件未变化时再次读取返回空串。析构只尝试关闭一次，忽略关闭错误，保留原读取错误。不要手动关闭 `file.fd`。 |
| `std.fs` 的 `read_file(&path) -> str raises Error` | 一次打开、读取并关闭。读取失败时将路径补入原错误的 `note` 并重新抛出。读取成功但关闭失败时报告 `IoCode.Close`。 |
| `std.io` 的 `read_all_fd(fd)`、`read_stdin()` | 均为 `-> str raises Error`。从给定描述符或标准输入读到 EOF，无论成功失败都由调用方保留描述符。 |

以上读取都返回独立字符串，空文件返回空串，失败时丢弃部分结果。输入需要能完整放入内存。

- `std.fs` 的 `write_file(&path, &data)` 截断或创建，`append_file(&path, &data)` 追加或创建。两者均为 `-> void raises Error`，只关闭一次。写入和关闭同时失败时保留写入错误，文件可能已部分修改。文件接口拒绝含 NUL 的路径。采用 Linux 打开标志，新文件权限为 0666 再应用 umask。
- `std.io` 的 `write_all_fd(fd, &text)` 处理短写并返回是否写完。描述符由调用方关闭。读写遇到底层错误即失败，不区分 errno，不保证原子替换或落盘。
- `std` 的 `print`、`println` 写标准输出，`eprint`、`eprintln` 写标准错误。`std.io` 的 `write_fd(fd, text)` 写指定描述符。这些函数按完整字节长度输出，忽略写错误。可用 `from std import exit` 导入 `exit(code)` 退出程序。

用 `from std.io import IoCode` 引入错误分类。`err.code` 对应 `int(IoCode.Open)`（1）、`int(IoCode.Read)`（2）、`int(IoCode.Write)`（3）或 `int(IoCode.Close)`（4）。`err.note` 给出操作和路径或描述符。路径含 NUL 时只报告原因，避免显示截断的路径。

## JSON 对象

`Json.parse<Config>(text)` 由 `coffee2` 驱动生成解码函数。只需导入 `Json`，也可用 `from std.json import Json as Codec` 后调用 `Codec.parse<Config>(text)`。指定一个显式目标类型和一个文本实参。实参只求值一次，字段按声明顺序读取，失败时抛出读取器的原始 `Error`。

- 目标必须是有字段的顶层普通类。字段支持 `str`、`int`、`float`、`bool` 和同样满足条件的嵌套类。方法不参与解码。暂不支持空类、继承、接口、泛型、packed、递归类，以及数组、引用、枚举、类型别名和定宽数值字段。对象嵌套最多 128 层。
- 只读个别字段时，从 `std.json` 显式导入 `json_field_str`、`json_field_int`、`json_field_float`、`json_field_bool` 或 `json_field_object`，例如 `json_field_str(&text, "host")?`。它们借用文本和键，只查询当前对象的直接成员。`json_field_object` 返回子对象原文，字符串结果独立持有数据。
- 每次查询都校验整个对象，读取长度为 N 的对象的 K 个字段需 O(K × N) 时间。所需字段必须存在且唯一，不能为 `null`。额外字段只校验语法，允许数组和 `null`。容器深度上限为 128，根对象计为第 1 层。
- 从 `std.json` 导入 `JsonCode` 后可用 `err.code == int(JsonCode.Missing)` 判断缺键。其他分类为 `Syntax`、`Type`、`Range`、`Depth`、`Duplicate`。嵌套错误的字节偏移相对于当前对象。详见[字段读取与数值限制](JSON.md)和[编译器生成规则](../../coffee/driver/JSON_DECODE.md)。

## 借用、转移与清理

- 普通类参数 `x: T` 和方法的 `self` 默认共享借用。写接收者字段的方法要声明 `mut self`，修改参数用 `mut x: T`。调用时可省略 `mut`，例如 `parse_int(&text, value)` 与 `parse_int(&text, mut value)`。同一次调用中不能把同一对象同时作为共享和可写借用传入。
- 底层接口仍可用 `&mut T`。当前编译器仍允许通过底层 `&T` 函数形参写聚合字段，但局部共享别名 `let alias = &x` 禁止写字段。新接口建议用 `mut` 明示写入。
- 借用保留调用方的所有权。不能对借入的对象执行 `del`、将它交给 `take` 参数或直接返回它的所有权。`take x: T` 接收所有权，调用后原值不可再用。需要保留可复制的原值时传入 `clone x`。
- 非泛型类可定义 `def __drop__(self) -> void`。该方法不能带泛型参数，除接收者外无参数，不能抛错或手动调用。有析构方法的资源及包含它的聚合都不能 `clone`。普通局部资源可用 `del` 提前释放。正常离开作用域、提前返回或传播错误时，仍持有的资源按逆序清理。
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
| `std.strings` | `find(s, part)`、`find_from(s, part, start)`、`contains`、`starts_with`、`ends_with`、`bytes_equal` | `find` 和 `find_from` 未找到或起点无效时返回 -1，其余函数返回布尔值。空串匹配任意有效起点，包括末尾。 |
| `std.strings` | `split(s, sep)`、`join(&fields, sep)`、`replace(s, old, replacement)` | 从左到右匹配，保留首尾和连续分隔符产生的空字段。空分隔符返回单元素集合，空 old 保持原文。 |
| `std.strings` | `StringBuilder::new()`、`append`、`append_byte`、`append_int`、`build`、`length`、`clear` | append 借用字符串，字节超出 0–255 返回 False。build 生成独立字符串，clear 保留容量。 |
| `std.mem` | `IntBuf::new()`、`StrBuf::new()`、`push`、`get`、`pop`、`length`、`clear` | 越界读取或空集合弹出分别返回 0、空串。需要区分时先检查长度。IntBuf 另有 `set(i, x)`，越界返回 False。 |

`StrBuf.push` 通过 `take s: str` 接收字符串所有权，要保留原值用 `words.push(clone text)`。get 和 pop 返回独立字符串。集合和构建器用 `clone` 深复制，`take` 转移。通过方法操作，勿单独改写内部缓冲区和长度。

## 工具开发

- `std.numbers` 的 `parse_int(&s, mut value)` 接受可选正负号和至少一位十进制数字。空白、非法字节和超出有符号 64 位范围均返回 False，保持 value 原值。读取 value 要另起一条语句。`format_int(n)` 和 `format_hex(n)` 分别输出十进制和小写十六进制，负数保留负号。
- `std.path` 的 `path_join(base, child)` 遇到绝对子路径时采用子路径。`basename` 和 `dirname` 忽略尾部斜杠，无父目录时 dirname 返回点号。`extension` 返回最后一段扩展名，不带点，单个前导点不算扩展名。只处理斜杠路径，不解析符号链接或折叠 `..`。
- `std.args` 的 `read_args() -> StrBuf raises Error` 从 Linux `/proc/self/cmdline` 读取参数，返回含程序名的 StrBuf，读取失败传播原错误。`parse_cmdline(&raw)` 按 NUL 分隔，保留空参数。

## 定向验证

从仓库根目录创建 `target/v5/stdguide`，将 `TMPDIR`、`TMP`、`TEMP` 设为该目录的绝对路径。进入该目录，将 `../run` 的绝对路径加入 PATH，在此保存上面的 `config.cf`、`config.json` 和 `number.cf`。另准备一个内容为 `0` 的 `zero.txt`。

```sh
coffee2 config.cf -j 1 -I ../../../library -o config
./config
coffee2 number.cf -j 1 -I ../../../library/std/src -o number
./number zero.txt
tea test -j 1 --compiler "$PWD/../run/coffee2" -I ../../../library/std/src \
    ../../../library/std/tests/test_file.cf ../../../library/std/tests/test_io.cf \
    ../../../library/std/tests/test_json_errors.cf ../../../coffee/driver/tests/json_decode/config.cf
```

tea 在各自的 `target/test/<测试名>/` 下写入程序、日志、状态及样本文件。进入 `target/test/test_io/` 后可用普通测试生成的三字节文件检查重定向。

```sh
./bin --streams < input.bin > stdout.bin 2> stderr.bin
./bin --check-streams
```

本次使用 `target/v5/run/coffee2` 单线程验证。两个示例分别输出 `localhost:8080` 和 `0`，均返回 0。配置缺少 `port` 时返回 1。整数示例遇到非法整数、文件不存在或读取目录时返回 1，缺少参数时返回 2。上述 4 个测试均通过，两步重定向检查通过，标准输出 5 字节，标准错误 9 字节。另行运行的 `test_resource_contract.cf` 在沙箱中遇到 LeakSanitizer 运行错误，同一测试程序在沙箱外重跑通过。

历史验证中，v4 在 Linux x86-64 上通过了当时的 8 个标准库测试，覆盖集合扩容、全字节字符串、整数边界、路径与实参、空文件与大文件往返等。早期格式化字符串临时值泄漏修复后，这 8 个测试未再报告泄漏。异常接口迁移后，`test_args`、`test_fs`、`test_io` 及标准流重定向通过了启用泄漏检测的 AddressSanitizer 检查。本次未重跑整套标准库或上述标准库 AddressSanitizer 检查，尚未验证跨架构行为、强制短写和关闭失败注入。
