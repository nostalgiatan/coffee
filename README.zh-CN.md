<a href="https://github.com/nostalgiatan/coffee/tree/master/assets/brand"><img align="right" src="assets/brand/coffee-icon.svg" width="104" height="104" alt="Coffee 图标与头像"></a>

# Coffee

**一门面向原生工具和嵌入式插件的静态类型语言。**

[下载 v0.10.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.1) · [语言与工具指南](GUIDE.zh-CN.md) · [文档](docs/README.zh-CN.md) · [English](README.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee 用缩进组织代码，在编译时检查所有权。看函数签名就能知道调用会读取、修改还是接管资源。正常返回、提前返回和传播可恢复错误时，编译器都会插入相应的清理代码。你可以发布原生可执行文件，也可以在宿主程序里即时编译并运行模块。

## 第一个程序

把下面的代码保存为 `job.cf`。同一个任务依次经过三次调用。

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
|---|---|---|
| `show(job)` | `job: Job` 默认只读借用资源。 | 能 |
| `job.rename("index")` | `mut self` 允许修改字段，`clone name` 让任务持有独立的字符串。 | 能 |
| `run(job)` | `take job: Job` 将所有权交给 `run`。 | 不能 |

可以试着在 `run(job)` 后面再加一行 `show(job)`。编译器会在转移所有权的位置报告 **E302**，因为后面的读取仍然需要这个值。

## 运行示例

从[发行页](https://github.com/nostalgiatan/coffee/releases/latest)下载对应的压缩包和同名 `.sha256` 文件。[核对摘要](GUIDE.zh-CN.md#下载与验证)后完整解压。把 `job.cf` 放在解压后的工具包根目录，在该目录执行以下命令。

**Linux** · x86-64、AArch64 或 RV64

```bash
./bin/coffee2 job.cf -I library/std/src -o job
./job
```

**Windows** · x86-64 预览版，使用 PowerShell

```powershell
.\coffee2.exe job.cf -I library/std/src --no-cc -o job.exe
.\job.exe
```

两端的输出相同。

```text
queued draft
running index
```

### 试用 0.12.1 候选版 SDK

上面的命令适用于 v0.10.1。使用 Linux **0.12.1** 候选版压缩包时，保留并列的 `bin` 和 `library` 目录，把 `bin` 加入 `PATH`。此后从任意目录执行 `coffee2 job.cf -o job` 即可。也可以在空目录里新建项目。

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

用 `tea help check` 查看参数。[VS Code 扩展](editors/vscode/README.md)可以在受信任的工作区运行项目任务。需要实时诊断时，让 [LSP 客户端](coffee/lsp/README.zh-CN.md)启动 `tea lsp`。

### 在主分支试用新功能

[传感器示例](library/std/examples/sensor_preview.cf)从 JSON 读取数据，拒绝超出 `u16` 范围的读数。程序在 `clone` 生成的独立缓冲区中限制峰值，保留原始数据，用泛型函数里的 `sizeof(T)` 计算字节数。在源码目录中使用已加入 `PATH` 的 0.12.1 工具链运行。

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

可以在调用参数等[表达式位置使用 `match`](SYNTAX.zh-CN.md#match-语句)，例如 `scale(match ready: (True -> 10, False -> 0))`。[异步任务](docs/reference/async.zh-CN.md)可以在等待期间保留拥有所有权的类或嵌套缓冲区。取消任务时，Coffee 释放最后一次挂起时保存的值。

## 和其他语言有什么不同

| 你熟悉的语言 | 在 Coffee 中会遇到的变化 |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | 保留缩进、`def` 和直接赋值的写法。Coffee 在运行前检查类型，直接生成机器码，运行独立程序无需安装 Python。 |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Rust 的 `String` 按值传参时会移动。Coffee 的普通资源参数默认借用，接管所有权要在签名里写 `take`。底层代码仍可显式使用 `&T` 和 `&mut T`。 |
| C | 可以通过 [C 接口](docs/how-to/link-a-c-library.zh-CN.md)复用已有库。在 Coffee 中，`with` 和 `__drop__` 会在提前返回时清理持有的资源，编译器也会检查用 `?` 传播的[类型化错误](GUIDE.zh-CN.md#类型化错误)。 |

Coffee 采用确定性清理，不依赖追踪式垃圾回收。[自举编译器](coffee/driver/README.md)直接生成机器码，Linux 自举无需 Rust 和 LLVM。

## 从实际项目开始

安装包未包含的示例和测试可从 [v0.10.1 源码](https://github.com/nostalgiatan/coffee/tree/v0.10.1)获取。

| 目标 | 示例和工具 |
|---|---|
| 开发命令行工具 | [cfquery](apps/cfquery/README.md) 逐行筛选 JSONL。[Tea](docs/reference/tea.zh-CN.md) 负责编译、测试和离线打包。 |
| 提供本机 HTTP 服务 | [cfserver](apps/cfserver/README.zh-CN.md) 用非阻塞 IPv4 TCP 在一个线程上管理 32 个连接。只监听回环地址，每个连接按顺序处理至多 100 个请求，不提供 TLS。 |
| 分发二进制库 | 发布[一份 `.cflib`](docs/architecture/cflib.zh-CN.md)，Linux、Windows 和 macOS 上的编译器可按需链接函数，无需库源码即可检查类布局、借用与所有权转移。Linux 上可以用 [Tea 同时生成共享库和声明](coffee/tea/README.md#build-a-linux-shared-library)。 |
| 调度任务 | [在循环中挂起](docs/reference/async.zh-CN.md#在循环中挂起)，恢复后继续使用局部字符串、[泛型资源](library/std/tests/test_async_generic_owner.cf)和[动态下标指向的元素借用](library/std/tests/test_async_index.cf)。[`with` 资源](library/std/tests/test_async_with.cf)在取消时也会清理。静态应用可让[库资源](docs/reference/async.zh-CN.md#挂起时保留库资源)跨 `await`。在单线程上等待定时器、套接字，或[等待和取消子任务组](docs/reference/async.zh-CN.md#父任务管理子任务组)。 |
| 连接网络服务 | Linux、Windows 和 macOS 支持 IPv4 与 IPv6 的 [TCP](library/std/tests/test_tcp_ipv6_scope.cf) 和 [UDP](library/std/tests/test_udp_ipv6.cf)，可[查询 A 和 AAAA 记录](library/std/src/dns.cf)，也可使用 [HTTP 客户端和 WebSocket 服务端](library/std/README.zh-CN.md)。Linux 的可选 [HTTPS 包](library/tls/README.zh-CN.md) 使用 OpenSSL 3。 |
| 在线更换规则 | Linux 上的 [cfrules](apps/cfrules/README.zh-CN.md) 先试运行新的 JIT 模块，加载失败继续沿用旧规则。 |
| 编辑多文件项目 | [cflsp](coffee/lsp/README.zh-CN.md) 支持增量编辑、按类型补全、在 Linux、macOS 和 Windows 上跨工作区文件夹查找引用及重命名。[Tea](docs/reference/tea.zh-CN.md#版本与离线更新) 可更新本地依赖。Windows 还支持[中断恢复](docs/reference/tea.zh-CN.md#tea-recover)。 |
| 给宿主增加脚本能力 | [cfjit](GUIDE.zh-CN.md#嵌入-cfjit) 支持进程内调用和独立工作进程。可以从 [C API](coffee/jit/include/cfjit.h) 或 [Windows 工具包](coffee/platform/windows/README.zh-CN.md)开始。 |
| 嵌入计算逻辑 | [导出 WebAssembly 函数或原生对象](docs/reference/portable-targets.zh-CN.md)，供 macOS、Windows ARM64、FreeBSD 或无操作系统的宿主使用。 |
| 了解编译器 | 阅读[编译流水线](docs/reference/pipeline.zh-CN.md)，[检查机器码](docs/how-to/emit-machine-code.zh-CN.md)，或[运行测试](docs/how-to/run-the-tests.zh-CN.md)。 |

用 [`when`](SYNTAX.zh-CN.md) 在类型检查前选择导入。[Tea](docs/reference/tea.zh-CN.md) 和编辑器共享目标与特性选择。

Linux 上用 `cfjit --print-target` 查看 JIT 将生成哪种机器码。准备好 AArch64 版 `cfjit.aarch64` 和 QEMU 后，可直接运行 `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64`。[Tea](docs/reference/tea.zh-CN.md#tea-jit) 在编译前从来宾程序读取目标架构。

**当前限制**包括仅支持本地依赖，ELF 布局回放和 JIT 沙盒限 Linux，Windows 与 macOS 可从[模块库集合](docs/architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o)无源码重链接封闭应用，Windows 预览版只支持部分系统导入。Windows x64 和 ARM64 已可直接生成 EXE 和[单对象 DLL](coffee/ld/tests/pe-shared.md)，macOS 可直接链接可写全局变量和 [49 个 libSystem 函数](coffee/ld/tests/mach-imports.md)，其余导入仍需系统 SDK。详见[平台说明](GUIDE.zh-CN.md#当前限制)。

### 0.12.1 候选版的使用边界

| 范围 | 当前行为 |
|---|---|
| [模块编译](docs/architecture/compilation-sessions.zh-CN.md) | 各 IR 单元拥有独立的符号表和类型表，仍共享只读语法树与取址信息。全局变量按源码顺序初始化。 |
| [借用检查](docs/reference/cli.zh-CN.md) | Linux 增量构建可用 `-j` 并行检查所有权。常驻会话、Windows 和 macOS 原生构建仍串行检查这些区段。 |
| [跨 `await` 的引用](docs/reference/async.zh-CN.md) | 动态下标仅求值一次。调用返回的引用需要能沿唯一路径从已保存的所有者重建。编译器无法证明来源时，须在挂起前结束借用。 |
| [DNS](library/std/README.zh-CN.md) | A 和 AAAA 查询使用 UDP，别名链共用同一截止时间。截断应答会报错，暂不通过 TCP 重试，也没有内置 DNS 缓存。 |

## 可复现的验证结果

[模块化自举](docs/architecture/modular-bootstrap.md)只需一份清单和 CFL2 库即可重新链接编译器。下一代产物必须逐字节一致，并能复现普通整编的编译器。

[CFL2 实测](docs/explanation/performance.md#current-toolchain)中，含 256 个导出函数的库为 **56,787 字节**，本机解码中位数为 **1.118 毫秒**。静态链接可以只解码所需函数。

Linux x86-64 的[完整编译器](docs/reference/profiles.zh-CN.md)为 **2,278,896 字节**，仅保留宿主目标为 **1,931,176 字节**。两者连续两代自举均逐字节一致。常规自举先从 **175 份库和一份清单**生成模块化编译器。日常修改可执行 `coffee/driver/tools/build-from-seed.sh DIR --modules-only`。此前 AArch64 和 RV64 也在 QEMU 中完成了[无源码重链接](docs/architecture/modular-bootstrap.md)。

Linux 的[常驻编译会话](docs/architecture/compilation-sessions.zh-CN.md)可以复用经过校验的导入语法树。[30 组配对测量](docs/architecture/performance-paths.md#local-work)中，修改编译器入口的一行代码，常驻中位数为 **75.0 毫秒**，p95 为 **82.9 毫秒**，新进程中位数为 **112.0 毫秒**。两条路径均完成校验和发布，产物逐字节一致。

首次联合检查后，可移走其余七个包，分别[修改词法和语法模块](coffee/driver/tools/check-component-edits.md)。每次只编译 **1 个单元，复用 178 个**，产物与干净构建逐字节一致。拆分会限制跨单元内联，修改依赖可能更慢。[优化器实验](docs/architecture/optimizer.zh-CN.md)说明了哪些控制流信息可以跨轮复用。可[在本机复测](docs/explanation/performance.md#reproduce-the-bootstrap)。

[增强版 CI](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) 在 **Linux x86-64、Linux ARM64 和 Windows x86-64 各验证了 4,096 次 HTTP 响应**。Linux x86-64 的嵌入测试还校验了 100 万次 JIT 调用。这些测试验证负载下的正确性，耗时会随机器和运行环境变化。

类型错误会注明预期和实际类型，所有权错误会在来源明确时标出首次移动位置。Linux 编辑器可用 [`coffee2 --diagnostics=json`](docs/reference/cli.zh-CN.md)。Linux、macOS 和 Windows 上的 [`tea test --json`](docs/reference/tea.zh-CN.md) 都会逐行报告测试结果。[`--dev-link`](docs/architecture/compilation-sessions.zh-CN.md) 可在开发时复用兼容的代码布局。

[语法](SYNTAX.zh-CN.md) · [标准库](library/std/README.zh-CN.md) · [编辑器接入](coffee/lsp/README.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md) · [使用反馈](https://github.com/nostalgiatan/coffee/issues/new/choose) · [署名](NOTICE)
