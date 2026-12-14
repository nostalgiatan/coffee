# Coffee

**一门面向原生工具和嵌入式插件的静态类型语言。**

[下载 v0.10.0](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.0) · [语言与工具指南](GUIDE.zh-CN.md) · [文档](docs/README.zh-CN.md) · [English](README.md) · [Apache-2.0](LICENSE) · [![CI](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/nostalgiatan/coffee/actions/workflows/ci.yml)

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

## 和其他语言有什么不同

| 你熟悉的语言 | 在 Coffee 中会遇到的变化 |
|---|---|
| [Python](https://docs.python.org/3/library/typing.html) | 保留缩进、`def` 和直接赋值的写法。Coffee 在运行前检查类型，直接生成机器码，运行独立程序无需安装 Python。 |
| [Rust](https://doc.rust-lang.org/book/ch04-01-what-is-ownership.html) | Rust 的 `String` 按值传参时会移动。Coffee 的普通资源参数默认借用，接管所有权要在签名里写 `take`。底层代码仍可显式使用 `&T` 和 `&mut T`。 |
| C | 可以通过 [C 接口](docs/how-to/link-a-c-library.zh-CN.md)复用已有库。在 Coffee 中，`with` 和 `__drop__` 会在提前返回时清理持有的资源，编译器也会检查用 `?` 传播的[类型化错误](GUIDE.zh-CN.md#类型化错误)。 |

Coffee 采用确定性清理，不依赖追踪式垃圾回收。[自举编译器](coffee/driver/README.md)直接生成机器码，Linux 自举无需 Rust 和 LLVM。

## 从实际项目开始

下表以 `master` 为准。HTTP 长连接、编辑器分析缓存和 Windows 依赖更新在 v0.10.0 后加入，请用源码构建。

| 目标 | 示例和工具 |
|---|---|
| 开发命令行工具 | [cfquery](apps/cfquery/README.md) 逐行筛选 JSONL。[Tea](docs/reference/tea.zh-CN.md) 负责编译、测试和离线打包。 |
| 提供本机 HTTP 服务 | [cfserver](apps/cfserver/README.zh-CN.md) 用非阻塞 IPv4 TCP 在一个线程上管理 32 个连接。只监听回环地址，每个连接按顺序处理至多 100 个请求，不提供 TLS。 |
| 编辑多文件项目 | [cflsp](coffee/lsp/README.zh-CN.md) 检查未保存的导入、复用诊断并按类型补全成员。[Tea](docs/reference/tea.zh-CN.md#版本与离线更新) 可在 Linux 和 Windows 更新本地依赖。 |
| 给宿主增加脚本能力 | [cfjit](GUIDE.zh-CN.md#嵌入-cfjit) 支持进程内调用和独立工作进程。可以从 [C API](coffee/jit/include/cfjit.h) 或 [Windows 工具包](coffee/platform/windows/README.zh-CN.md)开始。 |
| 了解编译器 | 阅读[编译流水线](docs/reference/pipeline.zh-CN.md)，[检查机器码](docs/how-to/emit-machine-code.zh-CN.md)，或[运行测试](docs/how-to/run-the-tests.zh-CN.md)。 |

**当前限制**包括仅支持本地依赖，增量构建和 JIT 沙盒限 Linux，Windows 预览版只支持部分系统导入。暂不支持 macOS。详见[平台说明](GUIDE.zh-CN.md#当前限制)。

## 可复现的验证结果

当前 Linux x86-64 静态编译器为 **1,553,328 字节**。同一份源码[四组交替测试](docs/explanation/performance.md#front-end-and-ir-cleanup--2026-12-14)的整编中位数从 1.465 秒降至 1.365 秒，单改仍为 190 毫秒。两代自编译结果与种子逐字节相同。可以[在自己的机器上复测](docs/explanation/performance.md#reproduce-the-bootstrap)整编、缓存命中和单文件修改。

[增强版 CI](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) 在 **Linux x86-64、Linux ARM64 和 Windows x86-64 各验证了 4,096 次 HTTP 响应**。Linux x86-64 的嵌入测试还校验了 100 万次 JIT 调用。这些测试验证负载下的正确性，耗时会随机器和运行环境变化。

[语法](SYNTAX.zh-CN.md) · [标准库](library/std/README.zh-CN.md) · [编辑器接入](coffee/lsp/README.zh-CN.md) · [贡献指南](CONTRIBUTING.zh-CN.md) · [使用反馈](https://github.com/nostalgiatan/coffee/issues/new/choose) · [署名](NOTICE)
