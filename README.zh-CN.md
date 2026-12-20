&lt;a href=&quot;https://github.com/nostalgiatan/coffee/tree/master/assets/brand&quot;&gt;&lt;img align=&quot;right&quot; src=&quot;assets/brand/coffee-icon.svg&quot; width=&quot;104&quot; height=&quot;104&quot; alt=&quot;Coffee 图标与头像&quot;&gt;&lt;/a&gt;

# Coffee

**一门零 LLVM、全套工具 4 MB、自带 500 KB 嵌入式原生 JIT 的自举编程语言。**

[下载 v0.10.1](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.1) · [语言与工具指南](GUIDE.zh-CN.md) · [文档](https://www.google.com/search?q=docs%2FREADME.zh-CN.md) · [English](README.md) · [Apache-2.0](https://www.google.com/search?q=LICENSE) · [](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

Coffee 将类 Python 的缩进语法与编译期所有权检查、确定性资源清理结合在一起——**无追踪式 GC、不依赖 LLVM，Linux 自举甚至不需要 Rust 或 C 编译器**。你可以编译出独立原生可执行文件，也可以把 [cfjit](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h) 嵌入 C、Rust、Python 或 JS 宿主，在运行时加载并热更新 `.cflib` 插件。

- **4.03 MB 全套自举工具链**：`coffee2`（2.17 MB）、`cflsp`（792 KB）、`tea`（580 KB）、`cfjit`（500 KB）、`cfprof`（34 KB），Linux 下约 15 秒完成三阶段不动点自举。
- **亚毫秒级 JIT 冷启动**：空模块冷编译 + 执行中位数仅 **0.63 ms**（比 Python 3.11 快 14 倍，比 Node.js v18 / V8 快 185 倍），并支持 `.cim` 原生映像缓存。
- **贴近 `gcc -O2` 的计算性能**：支持无阻塞分代热更新（`cfjit_owner_replace`）、自动纯函数并发分析、跨平台工作进程隔离与 Linux 机器码校验沙盒（`--sandbox`）。

## 实测性能与体积

以下数据实测于 Intel Xeon 6985P-C（Linux x86-64，5 轮墙钟时间中位数，所有输出与退出码均与 GCC 12.2 `-O2 -march=x86-64` 及 Node.js v18.20 / V8 逐位校验一致）。为保持客观，表中同时保留了朴素递归 `fib(38)`（GCC 将单侧递归优化为循环，51 ms vs `cfjit` 126 ms，V8 为 403 ms）。更多历史记录见[性能说明](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md)与 [JIT 设计](https://www.google.com/search?q=docs%2Fexplanation%2Fjit-design.md)。





## 第一个程序

把下面的代码保存为 `job.cf`。看函数签名就能知道调用会读取、修改还是接管资源，正常返回和传播可恢复错误时编译器会自动插入清理代码。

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

试着在 `run(job)` 后面再加一行 `show(job)`，编译器会在转移所有权的位置报告 **E302**，因为后面的读取仍然需要这个值。

## 快速开始

### 1. 从源码约 15 秒完成自举（Linux x86-64 / AArch64）

无需宿主 C 编译器、Rust 或 LLVM：

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

构建完成后会在 `$W` 中生成 `coffee2`、`cfjit`、`tea`、`cflsp` 和 `cfprof`，并自动完成逐字节一致的不动点校验。

### 2. 使用预编译发行包运行

从[发行页](https://github.com/nostalgiatan/coffee/releases/latest)下载对应压缩包和同名 `.sha256` 文件，[核对摘要](https://www.google.com/search?q=GUIDE.zh-CN.md%23%E4%B8%8B%E8%BD%BD%E4%B8%8E%E9%AA%8C%E8%AF%81)后完整解压。把 `job.cf` 放在解压后的目录根目录并执行：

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

两端输出均为：

```text
queued draft
running index
```

### 3. 试用 0.12.2 候选版 SDK

上面的命令适用于 v0.10.1。使用 Linux **0.12.2** 候选版压缩包时，保留并列的 `bin` 和 `library` 目录，把 `bin` 加入 `PATH`，即可在任意目录执行 `coffee2 job.cf -o job`，或在空目录里初始化项目：

```bash
tea doctor
tea init hello
tea fmt --check
tea check --json
tea test --json -j 1
tea run
```

用 `tea help check` 查看参数。[VS Code 扩展](https://www.google.com/search?q=editors%2Fvscode%2FREADME.md)可在受信任工作区运行项目任务；需要实时诊断时，让 [LSP 客户端](https://www.google.com/search?q=coffee%2Flsp%2FREADME.zh-CN.md)启动 `tea lsp`。

### 在主分支试用新功能

[传感器示例](https://www.google.com/search?q=library%2Fstd%2Fexamples%2Fsensor_preview.cf)从 JSON 读取数据，拒绝超出 `u16` 范围的读数，在 `clone` 生成的独立缓冲区中限制峰值并保留原始数据，并用泛型函数里的 `sizeof(T)` 计算字节数：

```bash
coffee2 library/std/examples/sensor_preview.cf -I library -o sensor
./sensor
```

支持在调用参数等[表达式位置使用 match](https://www.google.com/search?q=SYNTAX.zh-CN.md%23match-%E8%AF%AD%E5%8F%A5)，例如 `scale(match ready: (True -> 10, False -> 0))`。[异步任务](https://www.google.com/search?q=docs%2Freference%2Fasync.zh-CN.md)在等待期间可保留拥有所有权的类或嵌套缓冲区，任务取消时自动释放最后一次挂起保存的值。

## 和其他语言有什么不同

| 你熟悉的语言 | 在 Coffee 中会遇到的变化 |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | 保留缩进、`def` 和简洁赋值。Coffee 在运行前检查类型并直接生成机器码，独立程序无需安装 Python。 |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Rust 的 `String` 按值传参会移动；Coffee 的普通资源参数默认借用，接管所有权需在签名写 `take`。底层代码仍可显式使用 `&T` 与 `&mut T`。 |
| C | 可通过 [C 接口](https://www.google.com/search?q=docs%2Fhow-to%2Flink-a-c-library.zh-CN.md)复用已有库。`with` 和 `__drop__` 在提前返回时确定性清理资源，编译器检查用 `?` 传播的[类型化错误](https://www.google.com/search?q=GUIDE.zh-CN.md%23%E7%B1%BB%E5%9E%8B%E5%8C%96%E9%94%99%E8%AF%AF)。 |

## 用 `cfjit` 构建嵌入式插件系统

`cfjit` 直接复用编译器同一套优化后端在内存中加载 `.cflib` 模块，提供简洁的 C ABI（[cfjit.h](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h)）及仓库内置的 **C / Rust / Python / JS(TS)** 绑定（`coffee/jit/bindings/`）：

- **无阻塞热更新**：托管上下文（`cfjit_owner_new` / `cfjit_owner_replace`）发布新版模块时不阻塞正在执行的旧调用，旧映射在最后一个活跃调用结束后自动回收。
- **自动并发分析**：纯函数导出与可重入宿主回调（`cfjit_register_parallel`）自动允许跨线程并发执行，写共享状态的插件自动退回互斥。
- **跨平台隔离与沙盒**：Linux 和 Windows x86-64 DLL 均支持带超时的独立工作进程（`CFJIT_WORKER`）；Linux 下进一步支持 W^X 分页隔离与机器码验证沙盒（`CFJIT_SANDBOX`）。

## 从实际项目开始

安装包未包含的示例和测试可从 [v0.10.1 源码](https://github.com/nostalgiatan/coffee/tree/v0.10.1)获取。

| 目标 | 示例和工具 |
|---|---|
| 开发命令行工具 | [cfquery](https://www.google.com/search?q=apps%2Fcfquery%2FREADME.md) 逐行筛选 JSONL。[Tea](https://www.google.com/search?q=docs%2Freference%2Ftea.zh-CN.md) 负责编译、测试和离线打包。 |
| 提供本机 HTTP 服务 | [cfserver](https://www.google.com/search?q=apps%2Fcfserver%2FREADME.zh-CN.md) 用非阻塞 IPv4 TCP 在单线程管理 32 个连接（回环地址，不含 TLS）。 |
| 分发二进制库 | 发布[一份 .cflib](https://www.google.com/search?q=docs%2Farchitecture%2Fcflib.zh-CN.md)，Linux、Windows 和 macOS 上的编译器可按需链接并无源码检查类布局、借用与所有权转移。Linux 上可用 [Tea 同时生成共享库和声明](https://www.google.com/search?q=coffee%2Ftea%2FREADME.md%23build-a-linux-shared-library)。 |
| 调度异步任务 | [在循环中挂起](https://www.google.com/search?q=docs%2Freference%2Fasync.zh-CN.md%23%E5%9C%A8%E5%BE%AA%E7%8E%AF%E4%B8%AD%E6%8C%82%E8%B5%B7)，恢复后继续使用字符串、[泛型资源](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_generic_owner.cf)和[动态下标借用](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_index.cf)。[with 资源](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_async_with.cf)取消时自动清理，支持[父任务管理子任务组](https://www.google.com/search?q=docs%2Freference%2Fasync.zh-CN.md%23%E7%88%B6%E4%BB%BB%E5%8A%A1%E7%AE%A1%E7%90%86%E5%AD%90%E4%BB%BB%E5%8A%A1%E7%BB%84)。 |
| 连接网络服务 | Linux、Windows 和 macOS 支持 IPv4/IPv6 的 [TCP](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_tcp_ipv6_scope.cf) 与 [UDP](https://www.google.com/search?q=library%2Fstd%2Ftests%2Ftest_udp_ipv6.cf)，支持 [DNS A/AAAA 查询](https://www.google.com/search?q=library%2Fstd%2Fsrc%2Fdns.cf)、[HTTP 客户端和 WebSocket 服务端](https://www.google.com/search?q=library%2Fstd%2FREADME.zh-CN.md)。Linux 可选 [HTTPS 包](https://www.google.com/search?q=library%2Ftls%2FREADME.zh-CN.md)（OpenSSL 3）。 |
| 在线更换规则 | Linux 上的 [cfrules](https://www.google.com/search?q=apps%2Fcfrules%2FREADME.zh-CN.md) 先试运行新 JIT 模块，加载失败自动保留旧规则。 |
| 编辑多文件项目 | [cflsp](https://www.google.com/search?q=coffee%2Flsp%2FREADME.zh-CN.md) 支持增量编辑、按类型补全、跨工作区查找引用及重命名。[Tea](https://www.google.com/search?q=docs%2Freference%2Ftea.zh-CN.md%23%E7%89%88%E6%9C%AC%E4%B8%8E%E7%A6%BB%E7%BA%BF%E6%9B%B4%E6%96%B0) 支持本地依赖更新，Windows 另支持[中断恢复](https://www.google.com/search?q=docs%2Freference%2Ftea.zh-CN.md%23tea-recover)。 |
| 给宿主增加脚本能力 | [cfjit](https://www.google.com/search?q=GUIDE.zh-CN.md%23%E5%B5%8C%E5%85%A5-cfjit) 支持进程内调用和独立工作进程，可从 [C API](https://www.google.com/search?q=coffee%2Fjit%2Finclude%2Fcfjit.h) 或 [Windows 工具包](https://www.google.com/search?q=coffee%2Fplatform%2Fwindows%2FREADME.zh-CN.md)开始。 |
| 嵌入计算逻辑 | [导出 WebAssembly 函数或原生对象](https://www.google.com/search?q=docs%2Freference%2Fportable-targets.zh-CN.md)，供 macOS、Windows ARM64、FreeBSD 或无操作系统宿主使用。 |
| 了解编译器 | 阅读[编译流水线](https://www.google.com/search?q=docs%2Freference%2Fpipeline.zh-CN.md)，[检查机器码](https://www.google.com/search?q=docs%2Fhow-to%2Femit-machine-code.zh-CN.md)，或[运行测试](https://www.google.com/search?q=docs%2Fhow-to%2Frun-the-tests.zh-CN.md)。 |

用 [`when`](SYNTAX.zh-CN.md) 在类型检查前选择导入。Linux 上可用 `cfjit --print-target` 查看目标架构，或用 `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64` 在 QEMU 下跨架构运行。

## 当前限制

目前仅支持本地依赖；ELF 布局回放与 JIT 机器码沙盒限 Linux；Windows 与 macOS 可从[模块库集合](https://www.google.com/search?q=docs%2Farchitecture%2Fmodular-bootstrap.md%23windows-pe-and-macos-mach-o)无源码重链接封闭应用。Windows x64 和 ARM64 已可直接生成 EXE 和[单对象 DLL](https://www.google.com/search?q=coffee%2Fld%2Ftests%2Fpe-shared.md)，macOS 可直接链接可写全局变量和 [49 个 libSystem 函数](https://www.google.com/search?q=coffee%2Fld%2Ftests%2Fmach-imports.md)，其余导入仍需系统 SDK。详见[平台说明](https://www.google.com/search?q=GUIDE.zh-CN.md%23%E5%BD%93%E5%89%8D%E9%99%90%E5%88%B6)。

### 0.12.2 候选版的使用边界

| 范围 | 当前行为 |
|---|---|
| [模块编译](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.zh-CN.md) | 各 IR 单元拥有独立符号表与类型表，仍共享只读语法树与取址信息。全局变量按源码顺序初始化。 |
| [借用检查](https://www.google.com/search?q=docs%2Freference%2Fcli.zh-CN.md) | Linux 增量构建可用 `-j` 并行检查所有权；常驻会话、Windows 和 macOS 原生构建仍串行检查。 |
| [跨 await 的引用](https://www.google.com/search?q=docs%2Freference%2Fasync.zh-CN.md) | 动态下标仅求值一次；仅当编译器能沿唯一路径从已保存所有者重建时，才允许返回跨挂起引用。 |
| [DNS](https://www.google.com/search?q=library%2Fstd%2FREADME.zh-CN.md) | A 和 AAAA 查询使用 UDP 并共用截止时间；截断应答会报错，暂不通过 TCP 重试，无内置 DNS 缓存。 |

## 可复现的验证结果

- **逐字节一致的模块化自举**：[模块化自举](https://www.google.com/search?q=docs%2Farchitecture%2Fmodular-bootstrap.md)从 175 份 CFL2 库与一份清单构建编译器（此前也在 QEMU 下完成了 AArch64 与 RV64 无源码重链接）。Linux x86-64 [完整编译器](https://www.google.com/search?q=docs%2Freference%2Fprofiles.zh-CN.md)为 **2,278,896 字节**（仅宿主目标 **1,931,176 字节**），日常修改可执行 `coffee/driver/tools/build-from-seed.sh DIR --modules-only`。
- **毫秒级增量编译会话**：[30 组配对测量](https://www.google.com/search?q=docs%2Farchitecture%2Fperformance-paths.md%23local-work)中，修改编译器入口一行代码，[Linux 常驻会话](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.zh-CN.md)中位数为 **75.0 ms**（p95 **82.9 ms**），新进程为 **112.0 ms**，产物逐字节一致。单独[修改词法/语法模块](https://www.google.com/search?q=coffee%2Fdriver%2Ftools%2Fcheck-component-edits.md)仅重编 **1 个单元、复用 178 个**。
- **紧凑的 IR 解码**：[CFL2 实测](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md%23current-toolchain)中，256 个导出函数打包为 **56,787 字节**，解码中位数 **1.118 ms**。
- **负载 CI 校验**：[增强版 CI](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) 在 Linux x86-64、Linux ARM64 和 Windows x86-64 上**各验证了 4,096 次 HTTP 响应**，Linux x86-64 嵌入测试同时校验了 **100 万次 JIT 调用**。
- **结构化诊断与测试**：支持 `coffee2 --diagnostics=json`、[tea test --json](https://www.google.com/search?q=docs%2Freference%2Ftea.zh-CN.md) 与 [--dev-link](https://www.google.com/search?q=docs%2Farchitecture%2Fcompilation-sessions.zh-CN.md)。详见[优化器实验](https://www.google.com/search?q=docs%2Farchitecture%2Foptimizer.zh-CN.md)与[本机复测指引](https://www.google.com/search?q=docs%2Fexplanation%2Fperformance.md%23reproduce-the-bootstrap)。

[语法](SYNTAX.zh-CN.md) · [标准库](https://www.google.com/search?q=library%2Fstd%2FREADME.zh-CN.md) · [编辑器接入](https://www.google.com/search?q=coffee%2Flsp%2FREADME.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md) · [使用反馈](https://github.com/nostalgiatan/coffee/issues/new/choose) · [署名](https://www.google.com/search?q=NOTICE)
