<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee 图标与头像"></a>

# Coffee

[下载 v0.12.2](https://github.com/nostalgiatan/coffee/releases/tag/v0.12.2) · [语言与工具指南](GUIDE.zh-CN.md) · [文档](docs/README.zh-CN.md) · [English](README.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

> [!WARNING]
> Coffee 还没有稳定版。每次更新都可能改变语言接口、宿主绑定或模块格式。请固定项目使用的版本，按需升级。迁移前先读[版本说明](docs/releases/v0.12.2.zh-CN.md)，用匹配的编译器、运行时和绑定重新验证插件。

Coffee 用缩进划分代码块，在编译时检查类型和所有权。编译器本身用 Coffee 编写，可以直接生成独立的原生程序。你也可以把 [cfjit](coffee/jit/include/cfjit.h) 嵌入已有的应用，在运行时加载和替换 Coffee 函数。

## 在 Python 里调用 Coffee

假设宿主要计算一笔订单的金额。[这个插件](coffee/jit/tests/win64/plugin.cf)接收数量和以分为单位的单价。`c def` 让宿主能按 C 调用约定调用它。

```cf
c def price(quantity: int, cents: int) -> int:
    return quantity * cents
```

以下命令针对本仓库的 0.13 开发代码。先在 Linux 上[从种子构建工具链](docs/how-to/build-the-compiler.zh-CN.md)。在仓库根目录运行命令，另需 C 编译器和 Python 3。最后一步检查完整模块和入口签名。

```bash
W="$PWD/target/coffee-seed"
coffee/jit/tools/build-lib.sh "$W/coffee2" "$W/embed"
"$W/coffee2" coffee/jit/tests/win64/plugin.cf -j 1 --verify -O1 --emit-lib=runtime -o price.cflib
"$W/coffee2" --check-lib price.cflib --entry=price --signature='(i64,i64)->i64'
```

把下面的代码保存为 `host.py`。两笔订单共用同一个上下文。退出 `with` 时，运行时释放模块。只在进程内运行可信插件，插件崩溃会连带终止宿主。

```python
from pathlib import Path
import cfjit

with cfjit.Context.owner_new() as ctx:
    ctx.load(Path("price.cflib").read_bytes())
    print(ctx.call_i64("price", 3, 250))
    print(ctx.call_i64("price", 5, 120))
```

```bash
PYTHONPATH=coffee/jit/bindings/python CFJIT_LIB_DIR="$W/embed" python3 -B host.py
```

程序依次输出 `750` 和 `600`。用 Rust 时，可以[从声明生成绑定](docs/reference/managed-runtime.md#calling-from-a-host)，直接写 `api.price(3, 250)?`。另见 [Windows 构建步骤](coffee/jit/README.md#building-and-checking-the-win64-jit-locally)和 [C 接口](coffee/jit/include/cfjit.h)。

## 首次调用和重复调用

下图比较两个开发提交从加载模块到返回第一个结果的耗时。每轮使用 100 个新建的托管上下文，模块含 2,048 个导出函数，已读入内存。计时不含启动进程、创建上下文或从源码编译的时间。

![每个平台两轮独立测试的加载到首次返回中位数，单位为毫秒](assets/benchmarks/managed-jit.svg)

频繁调用短函数时，可以用 `cfjit_with_scope` 在循环期间固定模块版本。Linux x64 上，原生宿主按名称调用单参数函数的两轮 P50 为 89.145 和 70.408 ns，固定版本后为 5.771 和 4.169 ns。每轮取 100 组样本，每组对 4,096 次调用取平均值，包含进入和退出作用域的时间。Python 绑定的开销另算。

按需编译适合只用少数入口的宿主。若不预热就依次调用全部 10 万个导出，Linux x64 两轮总耗时分别增加 171.6% 和 168.2%。[完整报告](docs/reference/managed-runtime.md#public-baseline-for-013-development)列出了 P95、P99、内存和关闭耗时。原始数据见[首次调用](docs/reference/managed-timings.csv)和[原生 FFI](docs/reference/managed-scopes.csv)。

## 用 `cfjit` 运行插件

`cfjit` 用 Coffee 编译器的后端把 `.cflib` 中的 IR 编译成机器码。C 接口见 [cfjit.h](coffee/jit/include/cfjit.h)，C、Rust、Python 和 JS/TS 绑定在 `coffee/jit/bindings/`。

用 `cfjit_owner_new` 创建托管上下文。调用 `cfjit_owner_replace` 发布新版本后，已经开始的调用继续执行旧代码。最后一个读取旧版的调用返回后，运行时才回收旧映射。

无状态导出函数可以并发执行。有共享可变状态的插件需要独占执行。只有允许多个线程同时调用的宿主函数，才适合用 `cfjit_register_parallel` 注册。

在 Linux 和 Windows x86-64 上，可用 `CFJIT_WORKER` 在独立进程中运行插件并设置超时。[Windows 沙盒](docs/releases/v0.12.2.zh-CN.md)使用 Job Object。Linux 还支持 W^X 分页保护和验证机器码的线性内存沙盒（`CFJIT_SANDBOX`，命令行选项为 `--sandbox`）。

### 迁移到 runtime v2

使用 0.13 开发版时，需要[从源码重建无版本号和 v1 的 runtime 插件](docs/reference/managed-runtime.md)。符合条件的模块按调用入口编译。加载时仍要校验整个文件，首次调用还要检查并编译该入口依赖的函数。只调用少数导出时，这能缩短等待时间。遍历全部导出可能更慢。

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

## 快速开始

### 在 Linux x86-64 或 AArch64 上从源码构建

在仓库根目录运行以下命令。自举无需宿主 C 编译器、Rust 或 LLVM。

```
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"

```

构建完成后会在 `$W` 中生成 `coffee2`、`cfjit`、`tea`、`cflsp` 和 `cfprof`，并自动完成逐字节一致的不动点校验。

### 使用预编译发行包

从[发行页](https://github.com/nostalgiatan/coffee/releases/latest)下载对应压缩包和同名 `.sha256` 文件，[核对摘要](GUIDE.zh-CN.md#下载与验证)后完整解压。把 `job.cf` 放在解压后的目录根目录，按操作系统选择命令。

**Linux** · x86-64、AArch64 或 RV64

```
./bin/coffee2 job.cf -I library/std/src -o job
./job

```

**Windows** · x86-64 预览版，使用 PowerShell

```
.\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
.\job.exe

```

两个平台的输出相同。

```text
queued draft
running index
```

### 用 0.12.2 SDK 新建项目

上面的命令也适用于 v0.10.1。使用 Linux 0.12.2 压缩包时，保留并列的 `bin` 和 `library` 目录，把 `bin` 加入 `PATH`，即可在任意目录执行 `coffee2 job.cf -o job`，或在空目录里初始化项目。

```
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run

```

用 `tea help check` 查看参数。[VS Code 扩展](editors/vscode/README.md)可在受信任工作区运行项目任务。需要实时诊断时，让 [LSP 客户端](coffee/lsp/README.zh-CN.md)启动 `tea lsp`。

### 从源码运行传感器示例

[传感器示例](library/std/examples/sensor_preview.cf)从 JSON 读取数据，拒绝超出 `u16` 范围的读数。它用 `clone` 复制缓冲区，只在副本里限制峰值。泛型函数用 `sizeof(T)` 计算字节数。

```
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor

```

支持在调用参数等[表达式位置使用 match](SYNTAX.zh-CN.md#match-语句)，例如 `scale(match ready: (True -> 10, False -> 0))`。[异步任务](docs/reference/async.zh-CN.md)在等待期间可保留拥有所有权的类或嵌套缓冲区，任务取消时自动释放最后一次挂起保存的值。

## 从实际项目开始

查找 SDK 未附带的示例和测试时，请使用与编译器版本一致的源码。

| 目标 | 示例和工具 |
| ----- | ----- |
| 开发命令行工具 | [cfquery](apps/cfquery/README.md) 逐行筛选 JSONL。[Tea](docs/reference/tea.zh-CN.md) 负责编译、测试和离线打包。 |
| 提供本机 HTTP 服务 | [cfserver](apps/cfserver/README.zh-CN.md) 用非阻塞 IPv4 TCP 在单线程管理 32 个连接（回环地址，不含 TLS）。 |
| 分发二进制库 | 发布[一份 .cflib](docs/architecture/cflib.zh-CN.md)，Linux、Windows 和 macOS 上的编译器可按需链接函数。即使没有源码，编译器也能检查类布局、借用与所有权转移。Linux 上可用 [Tea 同时生成共享库和声明](coffee/tea/README.md#build-a-linux-shared-library)。 |
| 调度异步任务 | [在循环中挂起](docs/reference/async.zh-CN.md#在循环中挂起)，恢复后继续使用字符串、[泛型资源](library/std/tests/test_async_generic_owner.cf)和[动态下标借用](library/std/tests/test_async_index.cf)。[with 资源](library/std/tests/test_async_with.cf)取消时自动清理，支持[父任务管理子任务组](docs/reference/async.zh-CN.md#父任务管理子任务组)。 |
| 连接网络服务 | Linux、Windows 和 macOS 支持 IPv4/IPv6 的 [TCP](library/std/tests/test_tcp_ipv6_scope.cf) 与 [UDP](library/std/tests/test_udp_ipv6.cf)，支持 [DNS A/AAAA 查询](library/std/src/dns.cf)、[HTTP 客户端和 WebSocket 服务端](library/std/README.zh-CN.md)。Linux 可选 [HTTPS 包](library/tls/README.zh-CN.md)（OpenSSL 3）。 |
| 在线更换规则 | Linux 上的 [cfrules](apps/cfrules/README.zh-CN.md) 先试运行新 JIT 模块，加载失败自动保留旧规则。 |
| 编辑多文件项目 | [cflsp](coffee/lsp/README.zh-CN.md) 支持增量编辑、按类型补全、跨工作区查找引用及重命名。[Tea](docs/reference/tea.zh-CN.md#版本与离线更新) 支持本地依赖更新，Windows 另支持[中断恢复](docs/reference/tea.zh-CN.md#tea-recover)。 |
| 给宿主增加脚本能力 | [cfjit](GUIDE.zh-CN.md#嵌入-cfjit) 支持进程内调用和独立工作进程，可从 [C API](coffee/jit/include/cfjit.h) 或 [Windows 工具包](coffee/platform/windows/README.zh-CN.md)开始。 |
| 嵌入计算逻辑 | [导出 WebAssembly 函数或原生对象](docs/reference/portable-targets.zh-CN.md)，供 macOS、Windows ARM64、FreeBSD 或无操作系统宿主使用。 |
| 了解编译器 | 阅读[编译流水线](docs/reference/pipeline.zh-CN.md)，[检查机器码](docs/how-to/emit-machine-code.zh-CN.md)，或[运行测试](docs/how-to/run-the-tests.zh-CN.md)。 |

用 [`when`](SYNTAX.zh-CN.md) 在类型检查前选择导入。Linux 上可用 `cfjit --print-target` 查看目标架构，或用 `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64` 在 QEMU 下跨架构运行。

## 当前限制

包依赖只能来自本地。ELF 布局回放与 JIT 机器码沙盒仅支持 Linux。

Windows 与 macOS 可从[模块库集合](docs/architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o)无源码重链接封闭应用。Windows x64 和 ARM64 已可直接生成 EXE 和[单对象 DLL](coffee/ld/tests/pe-shared.md)，macOS 可直接链接可写全局变量和 [49 个 libSystem 函数](coffee/ld/tests/mach-imports.md)，其余导入仍需系统 SDK。详见[平台说明](GUIDE.zh-CN.md#当前限制)。

### 0.12.2 的限制

| 范围 | 当前行为 |
| ----- | ----- |
| [模块编译](docs/architecture/compilation-sessions.zh-CN.md) | 各 IR 单元拥有独立符号表与类型表，仍共享只读语法树与取址信息。全局变量按源码顺序初始化。 |
| [借用检查](docs/reference/cli.zh-CN.md) | Linux 增量构建可用 `-j` 并行检查所有权。常驻会话、Windows 和 macOS 原生构建仍串行检查。 |
| [跨 await 的引用](docs/reference/async.zh-CN.md) | 动态下标仅求值一次。仅当编译器能沿唯一路径从已保存所有者重建时，才允许返回跨挂起引用。 |
| [DNS](library/std/README.zh-CN.md) | A 和 AAAA 查询使用 UDP 并共用截止时间。截断应答会报错，暂不通过 TCP 重试，无内置 DNS 缓存。 |

## 构建与测试记录

[模块化自举](docs/architecture/modular-bootstrap.md)从 175 份 CFL2 库与一份清单构建编译器（此前也在 QEMU 下完成了 AArch64 与 RV64 无源码重链接）。Linux x86-64 [完整编译器](docs/reference/profiles.zh-CN.md)为 2,278,896 字节（仅宿主目标 1,931,176 字节），日常修改可执行 `coffee/driver/tools/build-from-seed.sh DIR --modules-only`。

[30 组配对测量](docs/architecture/performance-paths.md#local-work)中，修改编译器入口一行代码，[Linux 常驻会话](docs/architecture/compilation-sessions.zh-CN.md)中位数为 75.0 ms（p95 82.9 ms），新进程为 112.0 ms，产物逐字节一致。单独[修改词法/语法模块](coffee/driver/tools/check-component-edits.md)重编了 1 个单元，复用了 178 个。

[CFL2 实测](docs/explanation/performance.md#current-toolchain)中，256 个导出函数打包为 56,787 字节，解码中位数 1.118 ms。

[增强版 CI](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) 在 Linux x86-64、Linux ARM64 和 Windows x86-64 上各验证了 4,096 次 HTTP 响应，Linux x86-64 嵌入测试同时校验了 100 万次 JIT 调用。

支持 `coffee2 --diagnostics=json`、[tea test --json](docs/reference/tea.zh-CN.md) 与 [--dev-link](docs/architecture/compilation-sessions.zh-CN.md)。详见[优化器实验](docs/architecture/optimizer.zh-CN.md)与[本机复测指引](docs/explanation/performance.md#reproduce-the-bootstrap)。

[性能记录](docs/explanation/performance.md) · [JIT 设计](docs/explanation/jit-design.md) · [语法](SYNTAX.zh-CN.md) · [标准库](library/std/README.zh-CN.md) · [编辑器接入](coffee/lsp/README.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md) · [使用反馈](https://github.com/nostalgiatan/coffee/issues/new/choose) · [署名](NOTICE)
