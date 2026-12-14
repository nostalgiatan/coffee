# 在更多平台嵌入 Coffee

[English](portable-targets.md) | 简体中文

请使用当前源码构建的编译器。以下产物运行时无需安装 Coffee。

## 从 JavaScript 调用

保存为 `twice.cf`，无需入口函数或导入对象。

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

结果为 `42n`。JavaScript 用 BigInt 传递 Coffee 整数。编译器直接生成模块，Node 只用于演示加载。当前支持整数函数、分支、循环、递归和直接调用。模块导出函数，不使用线性内存，暂不支持全局变量、堆操作、浮点接口、间接调用或宿主导入。另见[可运行用例](../../coffee/driver/tests/test_wasm.mjs)。

## 从原生宿主调用

| 目标 | 产物 | 宿主职责 |
|---|---|---|
| `x86_64-macos`、`aarch64-macos` | Mach-O 对象，最低 macOS 11 | 链接系统库 |
| `aarch64-windows` | ARM64 COFF 对象 | 用宿主链接器生成 DLL 或 EXE |
| `x86_64-freebsd`、`aarch64-freebsd`、`riscv64-freebsd` | FreeBSD ELF64 对象 | 提供系统库和入口。尚未在 FreeBSD 上运行 |
| `x86_64-none`、`aarch64-none`、`riscv64-none` | ELF64 对象 | 提供启动代码、内存布局和外部符号。未验证开发板 |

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

九个原生目标须指定 `--emit-obj` 或 `--emit-flat`。[输出系统](../../coffee/ir/src/target_system.cf)决定 `std.platform.*` 导入目录，缺少适配器时直接报错。驱动不注入 Linux 系统调用桩，拒绝 `cf_syscall`、增量链接、调试映像和沙盒。macOS 与 FreeBSD 已提供[时钟和环境变量](../../library/std/README.zh-CN.md)适配器。

建议从固定参数的 64 位整数 C 接口开始。ARM64 的 macOS 和 Windows 最多支持八个 C 参数，不支持可变参数。Windows ARM64 拒绝大于等于 4096 字节的栈帧，尚无 SEH 展开记录。Mach-O 支持直接调用和只读字面量，暂不支持可写全局变量及函数地址重定位。详见[链接验证脚本](../../coffee/driver/tools/portable-checks.sh)。LLD 只作独立验证。[三个 Linux 标量目标](../architecture/scalar-objects.md)可用内置链接器连接 Coffee 对象。
