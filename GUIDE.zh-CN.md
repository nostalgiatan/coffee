# Coffee 语言与工具指南

[English](GUIDE.md) · [回到首页](README.zh-CN.md)

[资源管理](#读取修改和转移资源) · [文件与 JSON](#文件与-json) · [类型化错误](#类型化错误) · [构建与工具](#构建与工具) · [嵌入 cfjit](#嵌入-cfjit)

把 Coffee 源码写在 `.cf` 文件里，把项目配置放在 `coffee.toml` 里。缩进决定代码块的范围，编译器在运行前检查类型。编译器用 Coffee 自举，直接生成 x86-64、AArch64 和 RISC-V 64 位机器码。通过 `.cfc` 声明可以调用 C 函数，通过 `c def` 可以向 C 导出函数。

| 平台 | 编译和运行 | 项目与编辑器 |
| --- | --- | --- |
| Linux x86-64、AArch64、RV64 | ELF、原生链接、JIT、独立 worker 和沙盒 | [Tea](docs/reference/tea.zh-CN.md)、[cflsp](coffee/lsp/README.zh-CN.md)、分析工具 |
| [Windows x86-64 预览](coffee/platform/windows/README.zh-CN.md) | 内置 PE 链接、JIT、嵌入 DLL、带超时的独立 worker | Tea、cflsp、链接 COFF 的 cfld、统计进程开销的 cfprof |
| [macOS Intel 和 Apple Silicon](coffee/platform/macos/sdk/README.md) | 内置 Mach-O 链接、可信进程内 JIT | Tea、cflsp、链接 Mach-O 的 cfld、统计进程开销的 cfprof |

另有三个[实验性 Linux 目标](docs/architecture/targets.md)（`loongarch64-linux`、`ppc64le-linux`、`mips64el-linux`）。它们支持整数运算、分支、循环、模块内直接调用和递归，可生成静态 ELF，可用外部 LLD 链接受限标量对象，尚无 Coffee 运行时、JIT 或自举。

[语法参考](SYNTAX.zh-CN.md) · [中文文档](docs/README.zh-CN.md) · [标准库](library/std/README.zh-CN.md) · [编译器源码](coffee/) · [贡献指南](CONTRIBUTING.zh-CN.md)

## 下载与验证

从[发行页](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1)下载运行 Coffee 的宿主对应的 SDK 和同名 `.sha256` 文件。[七种发行包](docs/releases/v0.13.1.zh-CN.md#下载)覆盖 Linux x86-64、AArch64、RV64、支持 RVA23 的 RV64，Windows x86-64，以及 Intel Mac 和 Apple Silicon。移动时请保留完整的 SDK 目录。Coffee 尚未稳定，升级前请核对接口和模块格式。

在 Linux x86-64 上，先核对摘要，再解压。

```bash
sha256sum -c coffee-v0.13.1-linux-x86_64.tar.gz.sha256
tar -xzf coffee-v0.13.1-linux-x86_64.tar.gz
cd coffee-v0.13.1-linux-x86_64
export PATH="$PWD/bin:$PATH"
```

Apple Silicon 选择 `macos-aarch64`，Intel Mac 选择 `macos-x86_64`。Mac 二进制文件使用临时签名，未通过 Apple 公证。以 Apple Silicon 为例，执行以下命令。

```bash
shasum -a 256 -c coffee-v0.13.1-macos-aarch64.tar.gz.sha256
tar -xzf coffee-v0.13.1-macos-aarch64.tar.gz
cd coffee-v0.13.1-macos-aarch64
./smoke.sh
export PATH="$PWD/bin:$PATH"
```

在 Windows 上用 `Get-FileHash .\coffee-v0.13.1-windows-x86_64.zip` 核对摘要，完整解压后在工具包内执行 `.\smoke.cmd`。也可以[复现自举和编译计时](docs/explanation/performance.md#reproduce-the-bootstrap)，或[反馈实际体验](https://github.com/nostalgiatan/coffee/issues/new/choose)。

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

在 Linux 或 macOS 上，把 SDK 的 `bin` 加入 `PATH` 后，从解压目录根部运行。Linux 也可从仓库根目录使用[自行构建的编译器](#linux)。驱动会为未绑定的直接调用 `print(...)` 按需载入标准库。

```bash
coffee2 hello.cf -I library/std/src -j 1 -o hello
./hello
```

在 Windows 工具包目录内用 PowerShell 编译上面的 `hello.cf`。内置链接器直接生成 EXE，无需安装 MinGW-w64。包内自带的 `hello.cf` 是另一个可直接运行的示例。

```powershell
.\coffee2.exe hello.cf -I library/std/src --no-cc -o hello.exe
.\hello.exe
```

函数内首次给未绑定的名字赋值会创建局部变量。用 `let count: int = 0` 显式声明，后续赋值直接写 `count = 1`。`0..4` 不含 4。多分支条件写作 `if`、`elif`、`else`。比较先于 `not` 求值，再依次是 `and`、`or`。布尔值写作 `True` 和 `False`。行注释用 `#`，块注释用 `/* ... */`。

Coffee 模块可按名导入（`from std import println, eprintln as warn`）、开放导入（`from std.numbers import *`）或绑定模块别名（`import std.strings as strings`，调用 `strings.trim(&text)`）。`from libc import printf of c` 专用于 C 导入。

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

类实例用圆括号构造。有字段时逐个写出字段名和等号，如 `User(name="Ada")`。无字段类用 `Marker()`。静态方法和实例方法都用 `.` 调用。

`&T` 是只读引用。通过它不能写字段、改缓冲区元素或调用 `mut self` 方法。需要修改调用方的值时，声明 `mut x: T`，如 `mut name: str` 允许用 `name = "Coffee"` 重新绑定字符串。显式可变引用的类型写作 `&mut T`，借用表达式写作 `&mut value`。详见[参数与借用](SYNTAX.zh-CN.md#参数与借用)。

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

`Json.parse<T>` 可以解码普通类、具体泛型类、变长数组 `buf<T>` 和定长数组 `[T; N]`。字段和元素还支持 `str`、`int`、`float`、`bool`。例如 `Json.parse<buf<Config>>(text)?` 读取配置列表。递归模型的每个环都要经过能用空数组终止的 `buf<T>`。详见 [JSON 解码范围](coffee/driver/JSON_DECODE.md)。

处理大文件或管道时，可以用 [LineReader](library/std/README.zh-CN.md#流式逐行读取) 设置单行字节上限，逐行筛选。[JSONL 示例](library/std/examples/jsonl_filter.cf)读取标准输入，默认筛选 `keep` 为真的记录，也可以用 `--field 有效` 指定字段，或用 `--field 价 --equals -1.5` [精确比较 JSON 标量](library/std/JSON.md#标量比较)。输出保留原始行号，遇到坏行会报告并继续读取。

### 使用完整的命令行工具

[cfquery](apps/cfquery/README.md) 是一个用 Coffee 编写的 Tea 项目，能从管道和文件筛选 JSONL。下面的 Linux 示例输出 `2`，数值 `20e-1` 等于 `2`，字符串 `"2"` 不匹配。

```bash
(cd apps/cfquery && tea test -j 1 && tea build -j 1)
printf '%s\n' '{"level":2}' '{"level":"2"}' '{"level":20e-1}' |
  apps/cfquery/target/build/cfquery --field level --equals 2 --count
```

Windows 工具包内含 `cfquery.exe`。Linux 和 Windows 上均可执行 [`tea pack --deps`](docs/reference/tea.zh-CN.md#连同依赖离线复建) 将应用和传递依赖打成一个源码包。解包后 Linux 和 Windows 可以共用同一份项目目录。

### 在本机运行 HTTP 服务

[cfserver](apps/cfserver/README.zh-CN.md) 用 [`std.net` 和 `std.http`](library/std/README.zh-CN.md#tcp-和-http) 实现健康检查和二进制回显。Linux 上从仓库根目录运行以下命令。

```bash
(cd apps/cfserver && tea build -j 1 && target/build/cfserver --port 8080)
```

Windows 工具包中运行 `.\cfserver.exe --port 8080`。在浏览器打开 `http://127.0.0.1:8080/health` 会看到 `ok`。向 `/echo` 发送带 Content-Length 的 POST 请求可取回原始字节。服务只监听回环地址，通过非阻塞 TCP 同时处理至多 32 个连接。每连接按序处理至多 100 个请求，可发送 `Connection: close` 提前结束。此示例使用明文 HTTP。端口被占用时用 `--port 0`，从启动行读取地址。

### 调度任务和访问网络服务

用[两个协程](docs/reference/async.zh-CN.md)观察 `await` 如何交还控制权。要保持事件循环响应，可以等待套接字就绪再执行非阻塞读写。[HTTP 客户端和 WebSocket 服务端](library/std/README.zh-CN.md)提供同步接口。Linux 还可安装[可选 TLS 包](library/tls/README.zh-CN.md)访问 HTTPS。[规则服务](apps/cfrules/README.zh-CN.md)演示如何热更新受信任的本地 JIT 代码，并在失败时保留可用版本。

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

程序返回 42。`?` 将失败向外传递，`raises InputError` 允许传递 `InputError` 及其子类。调用方要覆盖 `calculate` 声明的整个范围，只捕获 `ZeroDivisor` 会报错。每个 `try` 只有一个 `except`，编译器检查最近的处理器。也可以用 `@catch(handler)` 为整个函数提供恢复值。详见[异常处理](SYNTAX.zh-CN.md#异常处理)。

## 构建与工具

### 工具与平台

0.13.1 SDK 已包含工具链管理器。部分库和平台工具需要从源码构建。

| 需求 | 用法 |
| --- | --- |
| 切换 SDK 或为项目固定版本 | 使用 0.13.1 SDK 自带的 [Tea 工具链管理器](coffee/tea/toolchain/README.md)。编译器和项目命令由选中的 SDK 提供。 |
| 在编辑器里读取词法单元和语法树 | 选用 `frontend` 功能组构建 [libtea](coffee/tea/lib/README.md)。解析源码时不会执行程序。 |
| 运行可信的单文件源码 | 本分支的 Linux、macOS、Windows 线程库支持 [`cfjit_load_source`](coffee/jit/windows/source.md)。先检查能力位与导出。已发布的 0.13.1 线程库需先编译 CFLIB。 |
| 分析编译各阶段的耗时 | 保存 `coffee2 --time=trace` 的输出，再[离线读取记录](coffee/prof/README.md#analyze-compiler-phases-offline)。Linux 的 `cfprof` 内置了读取功能，Windows 和 macOS 需要单独构建读取工具。 |

### Linux

在 x86-64 或 AArch64 Linux 上，仓库提供静态种子编译器。种子支持当前源码语法时，可用以下命令构建工具链。开发中的新语法可能需要先用同版本的 `coffee2`。

```bash
coffee/driver/tools/build-from-seed.sh target/coffee-seed
export PATH="$PWD/target/coffee-seed:$PATH"
```

| 命令 | 用途 |
| --- | --- |
| `coffee2 input.cf -o prog` | 编译并链接 |
| `coffee2 input.cf --emit-obj` | 只生成目标文件 |
| `coffee2 plugin.cf --shared -o libplugin.so` | 使用内置链接器构建共享库 |
| `coffee2 plugin.cf --pic --emit-obj -o plugin.o`，再执行 `cfld --shared plugin.o -o libplugin.so` | 将单个 Coffee PIC 目标文件链接为 ELF 共享库 |
| `coffee2 --inspect-lib plugin.cflib --json` | 读取[模块信息](docs/reference/ir-object.md#read-a-machine-readable-inventory)，runtime 模块还会列出显式引用的外部符号 |
| `coffee2 --check-lib plugin.cflib --target=x86_64-windows --json` | 部署前按目标平台完整检查函数。退出码为零时读取 JSON |
| `cfprof --json report.json -- ./prog` | 在 Linux x86-64、AArch64 或 RV64 上把采样报告写入新文件。采样器和被测程序的架构须一致 |
| `coffee2 input.cf --incremental target/obj -j 1` | 按源文件复用有效对象，适用于 Linux 和 Windows、macOS 上自包含的本机程序 |
| `coffee2 input.cf --modules target/units -j 1 -o app` | 为 Linux、Windows 或 macOS 保存[模块集合](docs/architecture/modular-bootstrap.md) |
| `coffee2 --link-modules target/units --incremental target/slots -o restored` | 从模块集合无源码重建同目标程序 |
| `coffee2 -c header.h` | 从 C 头文件生成 `.cfc` 声明 |
| `tea init hello` | 在当前目录创建可运行的项目和测试，拒绝覆盖 |
| `tea lock`、`tea lock --check` | 生成或核验[本地依赖锁](docs/reference/tea.zh-CN.md#tea-lock)，覆盖普通包、测试包和选中的原生静态库 |
| `tea pack --to FILE`、`tea unpack FILE --to DIR` | [离线分发一个源码包](docs/reference/tea.zh-CN.md#版本与离线更新)，校验 SHA-256 后解包 |
| `tea update NAME --path DIR [--test]` | 校验版本约束，替换指定依赖路径并更新整份锁 |
| `tea lsp` | 从项目根目录启动[原生语言服务器](coffee/lsp/README.zh-CN.md)，提供未保存文档诊断、定义跳转和名称补全 |
| `tea fmt --check src/main.cf` | 检查格式，去掉 `--check` 可写回 |
| `tea check --locked` | 核验依赖、编译并验证入口，跳过链接 |
| `tea std install --from library/std --to vendor/std` | [安装标准库快照](docs/reference/tea-std-install.zh-CN.md)，保留项目清单，拒绝覆盖 |
| `tea deps --test` | 查看本地源码路径与 [C 静态库的链接顺序](coffee/tea/NATIVE_DEPS.md) |
| `tea build`、`tea run` | 构建、运行 `coffee.toml` 中配置的入口 |
| `tea test -j 1` | 每次只运行当前包的一个测试。可复现测试可选 `--cache` |
| `tea prof --jit --seconds 5` | 在项目盘[采样 JIT 代码](docs/how-to/find-hot-spots.zh-CN.md)，时限 5 秒 |

在空目录依次运行 `tea init hello`、`tea lock`、`tea test --locked` 和 `tea run --locked`，最后会看到 `Hello, Coffee!`。这个 Linux 示例在 `PATH` 中只需 `tea` 和 `coffee2`。可选测试缓存和 JIT 缓存都由 Tea 扫描目录。见 [Tea 指南](docs/reference/tea.zh-CN.md)。

编译器包含 SSA 优化器和内置的 ELF、PE、Mach-O 链接器，自举无需 Rust 或 LLVM。`int(N)+`、`float(N)` 中的 `N` 按字节计，`int(4)+` 对应 C 的 `int`。

各阶段的测试可在对应包目录运行，包括 [兼容性测试](coffee/compat/)和[标准库测试](library/std/tests/)。另有用 Coffee 编写的[差分测试工具](coffee/driver/tools/differential.md)和[词法检查工具](coffee/lexer/tools/README.md)。

### Windows x86-64

Linux 上已有当前版 `coffee2` 时，可以直接交叉编译一个程序。[Windows 编译器自举](coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler)使用 Coffee 的 PE 链接器。构建整套 Windows 工具包仍需 MinGW-w64 处理 JIT 等工具的宿主适配代码。

```bash
coffee2 hello.cf -I library/std/src --target=x86_64-windows --no-cc -o hello.exe
coffee/platform/windows/build.sh target/win64
```

把整个 `target/win64` 目录复制到 Windows，进入该目录运行 `.\smoke.cmd`。接着可用 PowerShell 在空目录中创建并运行项目。

```powershell
$tools = (Get-Location).Path
New-Item -ItemType Directory -Path demo
Set-Location demo
& "$tools\tea.exe" init demo
& "$tools\tea.exe" lock
& "$tools\tea.exe" check --locked
& "$tools\tea.exe" test --locked -j 1
& "$tools\tea.exe" run --locked
```

最后一条命令打印 `Hello, Coffee!`，程序保存在 `target/build/demo.exe`。Windows Tea 支持 `init`、`deps`、`fmt`、`lock`、`pack`、`unpack`、`update`、`recover`、`check`、`build`、`run`、`test` 和 `lsp`。更新中断后从原项目目录执行 [tea recover](docs/reference/tea.zh-CN.md#tea-recover)。本地源码依赖的 `coffee.lock` 可与 Linux 共用。编辑器可在项目根目录启动 `tea.exe lsp --locked`，校验依赖后支持诊断、增量编辑、查找引用、重命名和按类型补全实例成员。详细步骤见 [Windows 指南](docs/reference/windows-backend.zh-CN.md)。

Windows 的 `cfld.exe hello.obj -o hello.exe` 可链接 Coffee COFF 目标文件。生成 DLL 用 `coffee2.exe plugin.cf --shared -o plugin.dll`。运行 `cfprof.exe -- .\hello.exe` 查看耗时、CPU 时间及峰值工作集。

### macOS

在 [Mac SDK](coffee/platform/macos/sdk/README.md) 根目录执行 `./smoke.sh` 即可自检，无需源码仓库。`cfld hello.o -o hello` 调用编译器内置的 Mach-O 链接器。生成动态库用 `coffee2 plugin.cf --shared -o libplugin.dylib`。macOS 和 Windows 上的 `cfprof -- program` 都统计单个进程的开销，不支持 Linux 的采样选项。

Mac 命令行工具 `cfjit main.cflib` 运行可信模块中无参数、返回 `int` 或 `void` 的 `main`。嵌入式 JIT 只支持在进程内运行可信模块，宿主须允许映射 JIT 可执行内存。Mac 不提供沙盒、worker 和进程任务接口。

### 嵌入 cfjit

宿主头文件、运行时和编译器应使用同一版本。从 0.12.x 升级时，先[重新构建 runtime 插件](docs/reference/managed-runtime.md)。新格式记录了 JIT 首次调用所需的函数依赖。

Windows 可用 [C 宿主](coffee/jit/tests/win64/host.c)或 [Coffee 宿主](coffee/jit/tests/win64/coffee_host.cf)加载 `cfjit.dll`。需要限制运行时间、隔离插件退出或崩溃时，使用 `cfjit.exe --worker`。进程隔离不限制文件和网络权限，只运行可信模块。详见[示例](coffee/platform/windows/README.zh-CN.md)。

Linux 上 `cfjit prog.cflib` 即时编译并执行模块，命令行可选 `--sandbox`。用 `cfjit --print-target` 查看当前运行目标。准备好 RV64 版 JIT 后，`qemu-riscv64 ./cfjit.riscv64 --print-target` 应输出 `riscv64-linux`。在项目中用 [Tea](docs/reference/tea.zh-CN.md#tea-jit) 一次完成编译与运行。

```bash
tea jit --runner qemu-riscv64 --jit ./cfjit.riscv64
```

Linux x86-64 和 AArch64 的 SDK 包含 `include/cfjit.h`、`lib/libcfjit.a` 和 `lib/libcfjit.so`。C 宿主链接时加 `-pthread`。两个 Mac 包的目录布局相同，动态库名为 `libcfjit.dylib`。Windows 包将头文件、`cfjit.dll` 和 GNU 导入库 `libcfjit.dll.a` 放在 SDK 根目录。两种 RV64 包仅提供 JIT 命令行工具。开发分支另提供 [MinGW 静态库及 MSVC 静态构建](coffee/platform/windows/README.md)。

从当前源码构建的五个嵌入式 SDK 均提供 `bindings/python`、`bindings/rust` 和 `bindings/js`。把 `CFJIT_LIB_DIR` 设为库目录的绝对路径，Windows 上设为 SDK 根目录。将 `bindings/python` 加入 `PYTHONPATH`，或将 `bindings/rust` 作为 Cargo 本地依赖。使用随包导入库的 Windows Rust 宿主选择 `x86_64-pc-windows-gnu` 目标。参见 [C、Python 和 Rust 接入测试](coffee/driver/tests/sdk/installed.py)和 [Linux 嵌入库构建脚本](coffee/jit/tools/build-lib.sh)。

JavaScript 和 TypeScript 宿主可导入 `bindings/js/cfjit.mjs` 直接调用，或通过 `bindings/js/cfjit_client.mjs` 连接本地宿主进程。两个模块均附带 TypeScript 声明。参见 [JS/TS 指南](coffee/jit/bindings/js/README.md)，离线时可阅读包内的 `bindings/js/README.md`。

Linux 宿主可直接使用 [C 接口](coffee/jit/include/cfjit.h)、[Rust 绑定](coffee/jit/bindings/rust/README.md)或 [Python 绑定](coffee/jit/bindings/python/README.md)。两种高级语言绑定都提供独立进程调用、常驻实例、模块热替换与批处理。按[本地接入步骤](coffee/jit/bindings/README.md)使用，编译器自举不依赖 Rust 或 Python。

对可信插件，可以用 [`cfjit_call_i64v` 和 `cfjit_call_void`](coffee/jit/include/cfjit.h) 在当前线程按名调用，传入 0 至 8 个 i64。不同实例可以同时执行。同一实例中，经过静态检查的无状态入口可并发执行。宿主通过 `cfjit_register_parallel` 承诺回调可重入且线程安全。读写模块状态、普通回调和加载替换仍独占实例。调用尚未全部结束时，冲突的操作返回 -6，卸载返回 -2。

静态链接的纯 Coffee 宿主可以用 [`cfjit_map_i64`](coffee/jit/tests/isolated/map.cf) 在同一进程内启动 1 至 16 个线程，批量调用无回调的纯整数函数。由一个线程管理实例和堆。需要隔离故障时，单线程宿主可以用 [`cfjit_submit_i64v` 和 `cfjit_submit_void`](coffee/jit/tests/isolated/jobs.cf) 并行提交最多 16 个快照任务，逐个等待或取消后关闭实例。

要隔离插件退出和崩溃时，单线程 Linux 宿主可用下表两组接口，在子进程执行入口。`run` 还将加载放在子进程内，父进程的模块表保持不变。

| 参数和结果 | 调用已加载模块 | 加载并调用传入的 `.cflib` |
| --- | --- | --- |
| 1 个 i64，返回 i64 | `cfjit_call_i64_isolated` | `cfjit_run_i64_isolated` |
| 0 至 8 个 i64，返回 i64 | `cfjit_call_i64v_isolated` | `cfjit_run_i64v_isolated` |
| 0 至 8 个 i64，无返回值 | `cfjit_call_void_isolated` | `cfjit_run_void_isolated` |

状态码 0 表示正常返回，整数结果仅在成功时写入 `out`。表中六个同步接口没有超时。多线程 Linux 宿主可用 [`cfjit_run`](coffee/jit/README.md#choose-an-execution-mode)，传入同版 `cfjit` 路径、模块字节、导出名和限制。选择 `CFJIT_WORKER` 执行可信原生代码，或 `CFJIT_SANDBOX` 验证机器码、拒绝宿主导入并关闭标准流。每次调用都创建新进程。插件退出、信号或陷阱、超时、沙盒拒绝分别返回 -4、-5、-7、-8。

命令行也能按名调用沙盒入口。下例用[示例模块](coffee/jit/tests/isolated/sample.cf)计算 40 + 2，在新建的结果文件中写入 `i64 42`。请使用尚不存在的结果路径。

```sh
coffee2 coffee/jit/tests/isolated/sample.cf -j 1 --emit-lib=runtime -o sample.cflib
cfjit --worker --sandbox --mem=8 --timeout-ms=2000 sample.cflib two i64 answer.txt 40 2
```

超时只回收直接子进程。沙盒堆限额不限制整个进程的内存。处理不可信输入还需操作系统权限与资源隔离。普通上下文中的 `cfjit_unsafe_sym` 返回未经签名检查的地址，使用期间必须保持模块已加载。托管上下文返回空指针。进程内直接调用和批处理仍可能因插件故障终止宿主。详见 [Coffee 声明](coffee/jit/include/cfjit.cfc)和[调用约束](coffee/jit/README.md#returning-plugin-failures-to-the-host)。

嵌入库支持最多 16 个共存实例，同名模块分别绑定。请保存库返回的句柄，跨实例模块号和已释放的句柄会被拒绝。替换后，宿主确认旧代码没有直接调用时再卸载。关闭实例会清理所有剩余模块。详见[实例生命周期与压力测试](coffee/jit/ISOLATION.md)。

[JIT 基准](coffee/jit/tools/bench-native.md)可分别测量冷启动、缓存命中、计算耗时和峰值内存。[产品路线](docs/architecture/jit-ecosystem.md)列出统一调用接口、多实例并发、各语言绑定与开发工具的交付顺序。

## 裸机开发

把以下代码保存为 `answer.cf`。`c def` 会导出名为 `answer` 的符号，供启动代码调用。

```coffee
c def answer() -> int:
    return 42
```

```bash
coffee2 answer.cf --target=aarch64-none --emit-obj --verify -o answer.o
```

`aarch64-none`、`riscv64-none` 和 `x86_64-none` 均可生成 ELF64 目标文件。需要自行提供板级启动代码、链接脚本、外设驱动和用到的运行时函数。[x86-64 示例](https://github.com/nostalgiatan/coffee/tree/v0.10.1/coffee/driver/tests/bare)已在 QEMU 中启动并通过串口输出 `CF42`。ARM64 和 RV64 目前只验证了目标文件生成和链接。尚不支持 32 位 Arm Cortex-M。

## 当前限制

- [LoongArch64、PPC64LE、MIPS64EL](docs/architecture/targets.md) 可生成标量静态程序及受限的可重定位对象。跨对象只验收了 Coffee 函数之间的固定 64 位整数调用。
- Windows 预览已通过 GitHub Actions [原生 Windows 工具包自检](https://github.com/nostalgiatan/coffee/actions/runs/49186196182)及 Wine 下的专项测试。当前支持同目标的多个 Coffee COFF 对象和指定的系统运行库、`cfjit.dll` 导入。机器码验证和静态运行时仍限 Linux。Windows 和 macOS 支持[本机源码增量编译](docs/reference/cli.zh-CN.md#增量缓存)，也可用 `--link-modules DIR --incremental CACHE` 复用模块的机器码。Windows 沙盒使用 Job Object。预编译函数也可用 MinGW-w64 封装成 [DLL 或静态库](coffee/ir/tools/winembed/README.md)。
- [可移植目标](docs/reference/portable-targets.zh-CN.md)包括带整数宿主接口、字符串和缓冲区的 WebAssembly 模块。Windows ARM64 可从源码构建编译器、Tea、LSP 和可信嵌入式 JIT。macOS 可用 `--no-cc` 直接链接可写全局变量和 [53 个 libSystem 函数](coffee/ld/tests/mach-imports.md)，其余导入需要 Apple 的链接工具。FreeBSD 和裸机目标需要外部链接器和启动环境。
- 依赖需放在本地，通过 `-I` 或 `coffee.toml` 配置查找路径。接口使用静态分派，匿名函数不能捕获局部变量。详见[项目现状](docs/explanation/status.md)。

## 许可证

Coffee 采用 [Apache License 2.0](LICENSE)，署名见 [NOTICE](NOTICE)。第三方组件沿用各自的许可。
