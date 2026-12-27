# 如何生成目标文件和检查机器码

[English](emit-machine-code.md)

先按[构建指南](build-the-compiler.zh-CN.md) 将 `target/coffee-seed` 加入 `PATH`。在 Linux 上进入 `prog.cf` 所在的目录。默认情况下，编译器为自身所在的平台生成机器码。

## 直接生成可执行文件

```bash
coffee2 prog.cf -o prog
./prog
```

## 只生成目标文件

```bash
coffee2 prog.cf --emit-obj -o prog.o
```

不给 `-o` 时,输出文件叫 `prog.cf.o`。

Linux 本机也可用系统工具链自行链接普通目标文件。

```bash
cc prog.o -o prog -lm
```

直接构建时，满足内置运行时条件的程序会自动尝试内置链接器 `cfld`。可用 `--static` 请求静态链接。程序也符合自动静态链接条件时，链接失败后仍可能回退到动态链接。调用其他 C 库时见[链接 C 库](link-a-c-library.zh-CN.md)。

## 交叉生成

以下三个命令分别生成 aarch64 Linux 对象、riscv64 Linux 静态程序和 Windows COFF 对象。运行跨架构程序需要对应机器或模拟器。Windows 目标默认由内置 PE 链接器链接它支持的程序。在 Linux 上交叉构建 Windows 可执行文件时，加 `--dynamic` 可选用 MinGW-w64。

```bash
coffee2 prog.cf --target=aarch64-linux --emit-obj -o prog.a64.o
coffee2 prog.cf --target=riscv64-linux --static -o prog.rv64
coffee2 prog.cf --target=x86_64-windows --emit-obj -o prog.obj
```

## 检查生成的指令

```bash
objdump -dr prog.o
```

## 调试

- 出现 `machine code: N functions could not be translated` 时，先看前面的 `no machine code for function` 定位函数，再用 `--emit-ir --verify --emit-obj` 检查进入后端的 IR。
- 想知道某个问题是不是后端造成的,把同一个程序用 `-O0` 编译,对比有没有优化器时的结果。

## 相关

- 后端约定与限制见 [x86-64](../reference/x86-backend.md)、[aarch64](../reference/aarch64-backend.md)、[riscv64](../reference/riscv64-backend.md) 和 [Windows](../reference/windows-backend.zh-CN.md)。
- 设计取舍:[后端的取舍](../explanation/backend-choices.md)
