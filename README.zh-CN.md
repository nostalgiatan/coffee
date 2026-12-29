<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee 图标与头像"></a>

# Coffee

[下载 v0.13.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1) · [语言与工具指南](GUIDE.zh-CN.md) · [文档](docs/README.zh-CN.md) · [English](README.md) · [Apache-2.0](LICENSE) · [安全报告](SECURITY.md) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee 是一门静态类型语言，用缩进划分代码块，在编译时检查所有权。编译器和 JIT 都用 Coffee 编写，共用原生代码生成后端。在 Linux 上，从仓库里的种子构建工具链，无需安装 C 编译器、Rust 或 LLVM。

> [!WARNING]
> Coffee 尚未稳定。每次更新都可能改动接口和模块格式。项目可以固定在已验证的版本，按需迁移。[升级到 v0.13.0](docs/releases/v0.13.0.zh-CN.md) 时，请从源码重建无版本号和 v1 格式的 runtime 插件。

查看 [0.13.1 发行说明](docs/releases/v0.13.1.zh-CN.md)和 [Tea、libtea、cfprof 的平台要求](GUIDE.zh-CN.md#工具与平台)。

想先写个独立程序，可以从[第一个程序](#第一个程序)开始。要在已有应用中调用 Coffee，下面用同一个函数演示两种做法。

## 在宿主程序里调用 Coffee

[计价函数](coffee/jit/tests/win64/plugin.cf)接收数量和单价，返回总价。金额以分为单位。`c def` 让它使用目标平台的 C 调用约定。

```cf
c def price(quantity: int, cents: int) -> int:
    return quantity * cents
```

规则固定时，可以直接把函数编译进共享库。需要在程序运行时换规则时，可以加载 `.cflib` 模块。两种做法都由 Coffee 生成机器码。

下面的命令使用仓库里的源文件。已有 Linux x86-64 或 AArch64 SDK 时，把 `SDK` 设为解压目录的绝对路径，再设置 `W="$SDK/bin"`。如果准备[自行构建工具链](docs/how-to/build-the-compiler.zh-CN.md)，请从仓库根目录打开 Bash，运行以下命令。

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

### 直接生成共享库

`coffee2 --shared` 用内置链接器生成这个库，不需要 C 编译器。应用加载编好的库即可，无需 JIT。

```bash
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o libprice.so
```

Windows x64 使用 `coffee2.exe coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o price.dll`。使用 [macOS SDK](coffee/platform/macos/sdk/README.md)时，运行 `coffee2 coffee/jit/tests/win64/plugin.cf -j 1 --verify --shared -o libprice.dylib`。在生成库的目录运行下面的 Python 3 代码，两笔订单的总价分别是 `750` 和 `600`。

```python
import ctypes
import sys
from pathlib import Path

name = {"win32": "price.dll", "darwin": "libprice.dylib"}.get(sys.platform, "libprice.so")
library = ctypes.CDLL(str(Path(name).resolve()))
price = library.price
price.argtypes = [ctypes.c_int64, ctypes.c_int64]
price.restype = ctypes.c_int64
print(price(3, 250))
print(price(5, 120))
```

### 用 JIT 加载插件

在同一个 Linux 终端里把函数编译成 runtime 模块。`--check-lib` 会解码整个模块，检查目标和入口签名。下面的 `-o` 显式指定文件名。省略它时，默认文件名含 CPU 和操作系统。

```bash
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify -O1 --emit-lib=runtime -o price.cflib
"$W/coffee2" --inspect-lib price.cflib --json
"$W/coffee2" --check-lib price.cflib --entry=price --signature='(i64,i64)->i64'
```

`--inspect-lib --json` 会输出模块记录的目标、ABI、特性和[显式引用的外部符号](docs/reference/ir-object.md#read-a-machine-readable-inventory)。部署前给 `--check-lib` 指定目标，例如 `--target=x86_64-windows`，可以提前发现[目标不匹配的模块](docs/reference/ir-object.md#check-a-library-before-transfer)。

可以直接用自举生成的 `cfjit` 在子进程中试算。结果文件必须是新文件，成功时内容为 `i64 750`。

```bash
result_dir=$(mktemp -d)
"$W/cfjit" --worker --timeout-ms=5000 price.cflib price i64 "$result_dir/total" 3 250
cat "$result_dir/total"
```

### 在 Python 进程内复用 JIT

Python 可以加载一次模块，让多笔订单共用一个上下文。把下面的代码保存为 `host.py`。退出 `with` 时，运行时会释放模块。进程内只应运行可信插件，插件崩溃可能终止宿主。

```python
from pathlib import Path
import cfjit

with cfjit.Context.owner_new() as ctx:
    ctx.load(Path("price.cflib").read_bytes())
    print(ctx.call_i64("price", 3, 250))
    print(ctx.call_i64("price", 5, 120))
```

Linux x86-64 和 AArch64 的 SDK 已包含 `libcfjit.so` 和 Python 绑定。在 `host.py` 和 `price.cflib` 所在目录执行以下命令。

```bash
PYTHONPATH="$SDK/bindings/python" CFJIT_LIB_DIR="$SDK/lib" python3 -B host.py
```

如果使用种子自举的工具链，请先用 [Linux 构建脚本](coffee/jit/tools/build-lib.sh)打包嵌入库。这一步用 `cc` 编译线程、进程和卸载代码，还需要 `ar` 和 `objcopy`。

```bash
coffee/jit/tools/build-lib.sh "$W/coffee2" "$W/embed"
PYTHONPATH=coffee/jit/bindings/python CFJIT_LIB_DIR="$W/embed" python3 -B host.py
```

结果仍为 `750` 和 `600`。如果换成 Rust 宿主，可以[从声明生成绑定](docs/reference/managed-runtime.md#calling-from-a-host)，直接调用 `api.price(3, 250)?`。热更新时，[托管上下文](coffee/jit/README.md#managed-contexts-on-linux)让正在执行的调用用完旧版，再回收旧代码。

### 在宿主进程内运行一段可信源码

使用本分支构建的线程库和配套 Python 绑定。已发布的 0.13.1 动态库没有这个入口。下面的调用直接从内存编译单个源码单元，无需启动 `coffee2`。

```python
import cfjit

if not getattr(cfjit, "has_source", lambda: False)():
    raise RuntimeError("This SDK requires a precompiled CFLIB")

with cfjit.Context.owner_new() as ctx:
    ctx.load_source("c def twice(x: int) -> int: return x * 2\n")
    assert ctx.call_i64("twice", 21) == 42
```

默认线程版允许不同上下文并行解析源码、检查语义和生成中间代码。托管上下文可以按入口生成机器码。含导入或多个文件时，请先构建 CFLIB。需要超时或隔离时，请保留受监督的独立进程。

## 首次调用和重复调用

上面的单函数示例会在加载时编译。含至少 10 个函数且满足[调用图和签名要求](docs/reference/managed-runtime.md#entry-driven-compilation)的模块，可以等宿主选定入口后再编译相关函数。

如果宿主每次请求都新建上下文，关闭耗时也会影响响应时间。[与 v0.13.0 的对照测试](docs/reference/managed-runtime.md#short-lived-contexts-and-direct-calls)覆盖创建上下文、加载 512 个函数、调用一个入口和关闭。Windows x64 两轮中位耗时分别从 362 降到 272 µs、从 380 降到 282 µs。macOS Intel 的中位耗时也下降了，但 P99 分别增加 16.2% 和 5.8%。

如果宿主重复调用同一函数，可以在 `cfjit_with_scope` 回调内复用固定版本。0.13.1 提供[按签名直接调用的接口](docs/reference/managed-runtime.md#calling-from-a-host)。Windows x64 原生宿主在作用域内连续调用双参数整数函数，两轮每次调用的平均耗时中位数均从 9.50 降到 4.08 ns。这个数字不含首次编译和 Python 开销。

### 按需编译的历史对照

下图比较 `0c67905` 和 `ac9aa5b`从加载模块到返回第一个结果的耗时。每轮使用 100 个新建的托管上下文，模块含 2,048 个导出函数，已读入内存。计时不含启动进程、创建上下文或从源码编译的时间。

![每个平台两轮独立测试的加载到首次返回中位数，单位为毫秒](assets/benchmarks/managed-jit.svg)

频繁调用短函数时，可以用 `cfjit_with_scope` 在循环期间固定模块版本。Linux x64 上，原生宿主按名称调用单参数函数的两轮 P50 为 89.145 和 70.408 ns，固定版本后为 5.771 和 4.169 ns。每轮取 100 组样本，每组对 4,096 次调用取平均值，包含进入和退出作用域的时间。Python 绑定的开销另算。

按需编译适合只用少数入口的宿主。若不预热就依次调用全部 10 万个导出，Linux x64 两轮总耗时分别增加 171.6% 和 168.2%。[完整报告](docs/reference/managed-runtime.md#public-baseline-for-013-development)列出了 P95、P99、内存和关闭耗时。原始数据见[首次调用](docs/reference/managed-timings.csv)和[原生 FFI](docs/reference/managed-scopes.csv)。

## 第一个程序

把这段代码保存为 `job.cf`。同一个任务先显示名称，再改名，最后交给执行函数。函数签名决定每一步能对任务做什么。无论函数正常返回还是传出可恢复的错误，编译器都会插入清理代码。

```coffee
class Job:
    name: str

    def rename(mut self, name: str):
        self.name = clone name

def show(job: Job):
    print(f"queued {job.name}\n")

def run(take job: Job):
    print(f"running {job.name}\n")

def main() -> int:
    job = Job(name="draft")
    show(job)
    job.rename("index")
    run(job)
    return 0
```

| 调用 | 签名允许做什么 | 调用后能否继续用 `job` |
| ----- | ----- | ----- |
| `show(job)` | `job: Job` 默认只读借用资源。 | 能 |
| `job.rename("index")` | `mut self` 允许修改字段，`clone name` 让任务持有独立的字符串。 | 能 |
| `run(job)` | `take job: Job` 将所有权交给 `run`。 | 不能 |

试着在 `run(job)` 后面再加一行 `show(job)`，编译器会在转移所有权的位置报告 **E302**，因为后面的读取仍然需要这个值。

### 使用预编译发行包

从[发行页](https://github.com/nostalgiatan/coffee/releases/tag/v0.13.1)下载对应压缩包和同名 `.sha256` 文件，[核对摘要](GUIDE.zh-CN.md#下载与验证)后完整解压。把 `job.cf` 放在解压后的目录根目录，按操作系统选择命令。

**Linux** · x86-64、AArch64、RV64 或支持 RVA23 的 RV64

**macOS** · Intel 或 Apple Silicon。[Mac SDK](coffee/platform/macos/sdk/README.md) 使用临时签名，未通过 Apple 公证。JIT 绑定仅供可信代码在进程内运行。

```bash
./bin/coffee2 job.cf -I library/std/src -o job
./job
```

**Windows** · x86-64 预览版，使用 PowerShell

```powershell
.\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
.\job.exe
```

三个平台的输出相同。

```text
queued draft
running index
```

### 用 0.13.1 SDK 新建项目

使用 Linux 压缩包时，保留并列的 `bin` 和 `library` 目录，把 `bin` 加入 `PATH`，即可在任意目录执行 `coffee2 job.cf -o job`，或在空目录里初始化项目。

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

用 `tea help check` 查看参数。[VS Code 扩展](editors/vscode/README.md)可在受信任工作区运行项目任务。需要实时诊断时，让 [LSP 客户端](coffee/lsp/README.zh-CN.md)启动 `tea lsp`。

<details>
<summary>更多语言示例</summary>

### 从源码运行传感器示例

[传感器示例](library/std/examples/sensor_preview.cf)从 JSON 读取数据，拒绝超出 `u16` 范围的读数。它用 `clone` 复制缓冲区，只在副本里限制峰值。泛型函数用 `sizeof(T)` 计算字节数。

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

支持在调用参数等[表达式位置使用 match](SYNTAX.zh-CN.md#match-语句)，例如 `scale(match ready: (True -> 10, False -> 0))`。[异步任务](docs/reference/async.zh-CN.md)在等待期间可保留拥有所有权的类或嵌套缓冲区，任务取消时自动释放最后一次挂起保存的值。

</details>

## 用 Tea 管理编译器版本

在 0.13.1 SDK 中，运行 `tea toolchain setup stable`，把输出的目录放到 PATH 最前面。
进入项目后，用 `tea toolchain doctor` 查看实际选中的版本。工具链管理器由 Coffee 编写，不需要 Python。
在线安装时，Windows 使用 WinHTTP，macOS 和 Linux 使用系统 libcurl。Linux 需要允许执行文件的 SDK 目录、glibc 2.34 或更高版本、支持 HTTPS 的 `libcurl.so.4` 和受信任的 CA 证书。用 `--archive` 离线安装时无需启动 HTTPS 客户端。
已发布的 v0.13.0 尚无该子命令，首次安装请看[工具链指南](coffee/tea/toolchain/README.md)。

`tea toolchain config` 显示当前目录和离线设置。给 `tea toolchain relocate` 传入一个尚不存在的绝对路径，
Tea 会复制并校验已安装的 SDK，再切换目录。启动器位置不变，无需重设 PATH。
用 `tea toolchain relocate --rollback` 切回原目录，用 `tea toolchain rollback` 恢复上一个默认版本。

## SDK 内容

七个压缩包都提供 `coffee2`、`tea`、`cflsp`、`cfjit`、`cfld` 和 `cfprof`。在 Linux 上，`cfld --shared plugin.o -o libplugin.so` 可链接单个用 `--pic` 编译的 Coffee ELF 目标文件。两种 RV64 包提供 JIT 命令行工具，其余五个包另含 C 头文件、原生 JIT 库及 Python 和 Rust 绑定源码。从当前源码构建这五个包时，`bindings/js` 还会包含 [JS/TS 绑定](coffee/jit/bindings/js/README.md)。[平台指南](GUIDE.zh-CN.md#下载与验证)列出了压缩包名称和各平台的工具差异。

## 继续阅读

- [C 接口](coffee/jit/include/cfjit.h)和[宿主绑定](coffee/jit/bindings/README.md)说明调用、借用和资源回收。Windows x64 可参考[本机构建步骤](coffee/jit/README.md#building-and-checking-the-win64-jit-locally)。
- [CFL2 文件格式](docs/reference/ir-object.md)区分可移植库与特定目标的运行时模块。[平台说明](GUIDE.zh-CN.md#当前限制)列出各平台的限制。
- [cfquery](apps/cfquery/README.md) 逐行筛选 JSONL。[cfserver](apps/cfserver/README.zh-CN.md) 在本机处理 HTTP 请求。[cfrules](apps/cfrules/README.zh-CN.md) 演示如何在服务运行时更换运费规则。
- [编译流水线](docs/reference/pipeline.zh-CN.md)、[模块化自举](docs/architecture/modular-bootstrap.md)和[测试指南](docs/how-to/run-the-tests.zh-CN.md)适合准备修改编译器的开发者。

[性能记录](docs/explanation/performance.md) · [JIT 设计](docs/explanation/jit-design.md) · [语法](SYNTAX.zh-CN.md) · [标准库](library/std/README.zh-CN.md) · [编辑器接入](coffee/lsp/README.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md) · [使用反馈](https://github.com/nostalgiatan/coffee/issues/new/choose) · [署名](NOTICE)
