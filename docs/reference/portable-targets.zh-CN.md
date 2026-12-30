# 在更多平台嵌入 Coffee

[English](portable-targets.md) | 简体中文

可以使用[预编译 SDK](../releases/v0.13.1.zh-CN.md#下载)或从源码构建编译器，再选择适合宿主的输出格式。运行生成的程序时无需安装 Coffee。

## 在部署前检查 SDK

从本分支构建的 SDK 在根目录提供两个单行文件。`VERSION` 记录不带 `v` 的编译器版本，`TARGET` 按编译器的参数顺序记录运行工具的宿主平台，例如 `x86_64-windows`、`aarch64-macos` 或 `riscv64-linux-rva23`。旧版压缩包可能缺少这些文件。

核对压缩包摘要并解压后，在仓库根目录执行以下命令。请按部署计划填写预期平台和版本。

```sh
python3 -B coffee/driver/tests/sdk/images.py ./coffee-v0.13.1-windows-x86_64 x86_64-windows 0.13.1
```

检查器无需运行目标程序，即可核对两个标识和七个工具的可执行文件头。系统库、CPU 扩展及宿主 ABI 仍需要原生测试。交叉编译时，生成程序的目标平台可以与 SDK 宿主不同。

## 从 JavaScript 调用

将代码保存为 `twice.cf`。这个示例不需要入口函数或导入对象。

```coffee
def twice(v: int) -> int:
    return v + v
```

```bash
coffee2 twice.cf --target=wasm32-none -o twice.wasm
node -e 'const code = require("fs").readFileSync("twice.wasm")
const mod = new WebAssembly.Module(code)
console.log(new WebAssembly.Instance(mod).exports.twice(21n))'
```

结果是 `42n`。纯整数程序无需线性内存。局部字符串与类型化缓冲区按需导出 `memory`。字符串使用 64 位小端字节长度、UTF-8 内容和末尾零。缓冲区可扩容，函数正常返回时回收临时空间。若带分配的调用触发陷阱，建议重建实例。暂不提供通用堆和 WASI。

在同目录的 `wasm_host.cfc` 中声明 `c def answer() -> int:`，用 `from wasm_host import answer of c` 导入。创建实例时传入第二个参数 `{wasm_host: {answer: () => 42n}}`。宿主接口限固定数量的整数参数和整数返回值。[可执行示例](../../coffee/driver/tests/test_wasm.mjs)覆盖字符串、缓冲区和导入。

## 原生目标与链接器

| 目标 | 产物与边界 |
|---|---|
| `x86_64-macos`、`aarch64-macos` | 输出 Mach-O 对象，支持可写全局变量和函数地址。原生同架构可执行文件默认走内置链接器，遇到不支持的函数导入时可回退到 SDK。`--shared` 直接生成 `.dylib`，只接受内置链接器支持的导入。自包含函数、只读常量与可写全局量可用 `--no-cc` 直接生成带临时签名的可执行文件，也可先用 `--link-objects` 组合。仍需 dyld 和 libSystem 启动。[三对象示例](portable-targets.md#choose-the-linker)。 |
| `aarch64-windows` | 输出 COFF 或用内置链接器从整程序对象或[多个同目标对象](windows-backend.zh-CN.md#链接多个-coffee-对象)生成控制台 EXE。用 `--shared` 可直接生成[导出具名函数的 DLL](../../coffee/ld/tests/pe-shared.md)。 |
| `x86_64-freebsd`、`aarch64-freebsd`、`riscv64-freebsd` | 输出 ELF64 对象。CI 在 FreeBSD x86-64 虚拟机中链接运行，另外两种架构只做交叉验证。 |
| `x86_64-none`、`aarch64-none`、`riscv64-none` | 输出 ELF64 对象。宿主提供启动代码和内存布局。 |

在仓库根目录编译[示例](../../coffee/driver/tests/portable/)。调用方通过固定签名引用另一个对象中的函数，第三个对象检查宿主的时钟与环境变量。

```bash
coffee2 coffee/driver/tests/portable/host.cf --target=aarch64-macos --emit-obj -o host.o
coffee2 coffee/driver/tests/portable/score.cf --target=aarch64-macos --emit-obj -o score.o
coffee2 library/std/tests/host/clock_env.cf -I library --target=aarch64-macos --emit-obj -o check.o
```

在 ARM64 Mac 上将三个对象放入仓库根目录，运行以下命令。Intel Mac 请统一改用 `x86_64-macos`。通过时退出码为零。

```bash
cc coffee/driver/tests/portable/check.c host.o score.o check.o -o check
./check
```

Coffee 可合并自身生成的 Mach-O 代码、直接调用、只读字面量和可写全局量，保留外部符号。上方命令中的 `host.o score.o` 可换成以下生成的 `combined.o`。内置链接器支持[53 个 libSystem 函数](../../coffee/ld/tests/mach-imports.md)。其他外部导入或函数地址交给系统链接器。Windows 和 macOS 均可用 `-I host.cflib --no-cc` 按需链接[二进制依赖](portable-targets.md#choose-the-linker)。

```bash
coffee2 --target=aarch64-macos --link-objects host.o score.o --emit-obj -o combined.o
coffee2 coffee/platform/windows/tests/hello.cf --target=aarch64-windows --no-cc -o hello.exe
```

在 ARM64 macOS 和 Windows 上，公开的 C 入口、直接 C 调用和类型化函数指针调用可使用 9 到 12 个固定参数。此时每个参数可为 64 位整数、指针或双精度浮点数（Coffee 的 `float`），返回值可为上述类型或 void。整数和指针使用 x0 到 x7，双精度浮点数独立使用 d0 到 d7。某组寄存器用完后，后续同类参数从入口栈指针开始依次占用 8 字节，调用方保持栈的 16 字节对齐。回调必须声明与目标匹配的 `def(...)` 签名，且不能带隐藏错误参数。`call_addr`、沙盒、变参和 JIT 向量接口保留原有限制。可对照[原生 C 调用方](../../coffee/driver/tests/portable/wide_entry.c)和 [Coffee 入口](../../coffee/driver/tests/portable/wide_entry.cf)检查混合参数的双向传递。

macOS 还支持通过栈传递[标量变参](../../coffee/ir/tests/darwin_varargs.md)。Windows ARM64 拒绝大于等于 4096 字节的栈帧，暂缺 SEH 展开记录。编译器根据[输出系统](../../coffee/ir/src/target_system.cf)选择标准库适配器。这些平台暂不支持 Linux 系统调用、ELF 布局回放、调试映像和沙盒。Windows 和 macOS 双架构可用[模块清单](../architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o)无源码重链接封闭程序，支持校验与复用对象和镜像，库变化后重新布局。

## 使用 macOS SDK

下载适合 Intel 或 Apple Silicon 的 [Mac SDK](../../coffee/platform/macos/sdk/README.md)，在解压目录中运行 `./smoke.sh`。二进制文件使用临时签名，未通过 Apple 公证。以下命令运行随包提供的嵌入示例。

```bash
./bin/coffee2 examples/plugin.cf --emit-lib=runtime -o price.cflib
./bin/coffee2 --check-lib price.cflib --entry=price --json
./examples/host price.cflib
```

宿主会打印 `42`。两个包都提供 `include/cfjit.h`、`lib/libcfjit.a`、`lib/libcfjit.dylib` 和 Python、Rust 绑定源码。从当前源码构建的包还会在 `bindings/js` 中提供 JS/TS 绑定。绑定仅支持在进程内运行可信代码，宿主须允许映射 JIT 可执行内存。Linux 的 worker、进程任务和沙盒接口在此不可用。

## 工具链预览与启动验证

从源码构建完整测试环境时，按[构建与运行命令](portable-targets.md#build-the-host-previews)在 Linux 生成目标对象，再在对应系统链接。macOS 双架构与 Windows ARM64 提供编译器、Tea、标准输入输出 LSP，以及供可信多线程宿主链接的 [C 嵌入测试](../../coffee/jit/portable/)。托管上下文支持并发调用与延迟回收。另行构建的[子进程测试](../../coffee/jit/README.md#portable-child-calls)仅适用于单线程宿主，能处理可信插件的崩溃和超时，只管理直接子进程，不提供沙盒。

构建 Mac 工具本身需要 Command Line Tools，Tea 仅支持整包编译和串行测试。Windows ARM64 暂无打包发行的 SDK。完整测试环境需要 MSVC 和 PowerShell 7。只构建 [Windows ARM64 编译器](../../coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler)时，用 PowerShell 7 和已有的 Coffee 编译器即可。

Windows ARM64 预览版复用 [Windows 的能力位](../../coffee/jit/windows/embed_gate.cf)，`cfjit_caps()` 会报告 127。这个数值高估了[可移植构建](../../coffee/jit/portable/build.sh)实际提供的接口。请按链接的符号使用 `cfjit_portable_run`。不能据此启用完整 DLL 的工作进程、沙盒、快照或异步任务接口。

Linux 上可用 `coffee/driver/tools/bare-x86_64.sh "$(command -v coffee2)" target/bare` 运行裸机启动测试。需要 GNU binutils、QEMU 系统模拟器和 PC 固件。测试核对 COM1 输出 `CF42` 和退出码 85。尚未验证开发板及其他架构启动。
