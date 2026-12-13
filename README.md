# Coffee

Coffee 是一门用缩进表示代码块的静态类型语言。源文件使用 `.cf`，项目配置写在 `coffee.toml`。编译器用 Coffee 自举，直接生成 x86-64、AArch64 和 RISC-V 64 位机器码。通过 `.cfc` 声明可以调用 C 函数，通过 `c def` 可以向 C 导出函数。

[语法参考](SYNTAX.md) · [中文文档](docs/README.md) · [标准库](library/std/README.md) · [编译器源码](coffee/) · [贡献指南](CLAUDE.md)

## 第一个程序

把下面的程序保存为 `hello.cf`。运行后输出 `count = 2`。

```coffee
def main() -> int:
    count = 0
    for i in 0..4:
        if i != 0 and not i == 2:
            count += 1
    print(f"count = {count}\n")
    return 0
```

在仓库根目录用当前版本的 `coffee2` 编译运行。驱动会为未绑定的直接调用 `print(...)` 按需载入标准库。

```bash
coffee2 hello.cf -I library/std/src -j 1 -o hello
./hello
```

函数内首次给未绑定的名字赋值会创建局部变量，也可写 `let count: int = 0`。`0..4` 不含 4。比较先于 `not` 求值，再依次是 `and`、`or`。布尔值写作 `True` 和 `False`。行注释用 `#`，块注释用 `/* ... */`。

## 读取、修改和转移资源

```coffee
class User:
    name: str

    def rename(mut self, name: str):
        self.name = clone name

def size(user: User) -> int:
    return len(user.name)

def save(take user: User) -> int:
    return size(user)

def main() -> int:
    user = User(name="Ada")
    before = size(user)
    user.rename("Coffee")
    return before + save(user)
```

程序返回 9。`size(user)` 只读借用，调用后仍可使用 `user`。方法要写字段就声明 `mut self`。`name` 是借来的字符串，存进字段前用 `clone` 取得独立副本。`save(user)` 把所有权交给 `take user`，调用后不能再读原变量。

普通函数用 `mut user: User` 借用并修改对象，调用时可省略 `mut`。标量也可用 `mut n: int` 原地修改。底层可变引用写作 `&mut T`。当前编译器仍允许通过 `&T` 形参写聚合内容，局部共享别名则只读。详见[参数与借用](SYNTAX.md#参数与借用)。

## 文件与 JSON

```coffee
from std.fs import File
from std.json import Json

class Config:
    port: int

def load(path: str) -> Config raises Error:
    with File.open(path)? as file:
        text = file.read()?
        return Json.parse<Config>(text)?

def main() -> int:
    try:
        config = load("config.json")
        print(f"{config.port}\n")
        return 0
    except Error as err:
        print(f"{err.message}\n")
        return 1
```

在运行目录放入内容为 `{"port":8080}` 的 `config.json`，程序会输出 `8080`。`with` 将文件的生命周期限定在块内，正常结束、提前返回或传播错误都会关闭文件。不能转移块内绑定的文件。`File` 定义了析构方法 `__drop__(self) -> void`。该方法由编译器自动调用，禁止手动调用。文件及持有文件的对象都不能克隆。

`Json.parse<Config>` 由编译器按字段生成解码代码，支持 `str`、`int`、`float`、`bool` 和嵌套普通类。详见[导入规则](coffee/driver/MODULES.md)和 [JSON 解码范围](coffee/driver/JSON_DECODE.md)。

## 类型化错误

```coffee
class InputError of Error:
class ZeroDivisor of InputError:

def divide(a: int, b: int) -> int raises ZeroDivisor:
    if b == 0:
        raise ZeroDivisor(42, "除数为零")
    return a // b

def calculate(n: int) -> int raises InputError:
    return divide(84, n)?

def main() -> int:
    try:
        return calculate(0)
    except InputError as err:
        return err.code
```

程序返回 42。`?` 将失败向外传递，`raises InputError` 允许传递 `InputError` 及其子类。调用方要覆盖 `calculate` 声明的整个范围，只捕获 `ZeroDivisor` 会报错。每个 `try` 只有一个 `except`，编译器检查最近的处理器。也可以用 `@catch(handler)` 为整个函数提供恢复值。详见[异常处理](SYNTAX.md#异常处理)。

## 构建与工具

在 x86-64 或 AArch64 Linux 上，仓库提供静态种子编译器。种子支持当前源码语法时，可用以下命令构建工具链。开发中的新语法可能需要先用同版本的 `coffee2`。

```bash
coffee/driver/tools/build-from-seed.sh target/coffee-seed
export PATH="$PWD/target/coffee-seed:$PATH"
```

| 命令 | 用途 |
| --- | --- |
| `coffee2 input.cf -o prog` | 编译并链接 |
| `coffee2 input.cf --emit-obj` | 只生成目标文件 |
| `coffee2 input.cf --incremental target/obj -j 1` | 按源文件增量编译，复用未变化的目标文件 |
| `coffee2 -c header.h` | 从 C 头文件生成 `.cfc` 声明 |
| `tea build`、`tea run` | 构建、运行 `coffee.toml` 中配置的入口 |
| `tea test -j 1` | 单线程运行当前包的测试 |

编译器包含 SSA 优化器、ELF 目标文件生成器和链接器 `cfld`，自举无需 Rust 或 LLVM。`cfjit` 提供即时编译和沙箱。`int(N)+`、`float(N)` 中的 `N` 按字节计，`int(4)+` 对应 C 的 `int`。

各阶段的测试可在对应包目录运行，包括 [兼容性测试](coffee/compat/)和[标准库测试](library/std/tests/)。另有用 Coffee 编写的[差分测试工具](coffee/driver/tools/differential.md)和[词法检查工具](coffee/lexer/tools/README.md)。

## 当前限制

- Windows 有编译后端，原生运行时和 JIT 尚未就绪。暂不支持 macOS。
- 尚无包管理器，也未移植第一代的 C 依赖图。接口使用静态分派，匿名函数不能捕获局部变量。
- 第一代 Rust/LLVM 编译器已归档，最后的标签为 `rust-stage0-final`。可查阅[历史文档](docs/legacy-rust/README.md)、[两代差异](docs/explanation/stage0.md)和[项目现状](docs/explanation/status.md)。
