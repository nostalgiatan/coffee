# 教程:写、编译并运行第一个 Coffee 程序

[English](first-program.md)

这篇教程带你写一个打印前十个斐波那契数的程序，编译并运行它，大约需要十分钟。最后两个可选步骤介绍如何查看机器码和手动链接程序。

在 x86-64 或 AArch64 Linux 上，如果还没有 `target/coffee-seed/coffee2`，请先[构建编译器](../how-to/build-the-compiler.zh-CN.md)。只有可选步骤需要 `objdump` 和系统的 C 编译器（`cc`）。

## 1. 写程序

在仓库根目录打开 Bash，运行以下命令。后续步骤都在这个示例目录里完成。

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
mkdir -p "$W/first-program"
cd "$W/first-program"
```

把以下代码保存为 `hello.cf`。请保留缩进，Coffee 用缩进表示代码块的范围。

```coffee
from libc import write of c

def fib(n: int) -> int:
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

def main() -> int:
    for i in 0..10:
        let value = fib(i)
        let line = f"fib({i}) = {value}\n"
        write(1, line, len(line))
    return 0
```

- `def fib(n: int) -> int` 定义一个接收整数、返回整数的函数。输入为 0 或 1 时，`fib` 直接返回输入值。输入更大时，它返回前两个斐波那契数之和。
- 程序从 `main` 开始执行。`0..10` 包含 0，不含 10。每轮循环用格式化字符串（`f"..."`）把 `i` 和 `value` 填入一行文字，末尾加上换行符（`\n`）。
- 第一行导入 `write` 的 C 声明。本次编译使用 Coffee 内置运行时提供的实现。`write` 把 `len(line)` 个字节写入标准输出（文件描述符 1）。

## 2. 编译

```bash
coffee2 hello.cf -j 1 -o hello
```

编译器生成本机机器码，并将其链接为 `-o` 指定的可执行文件 `hello`。这条命令成功时通常没有输出。

## 3. 运行

```bash
./hello
```

你应该看到以下十行输出。

```text
fib(0) = 0
fib(1) = 1
fib(2) = 1
fib(3) = 2
fib(4) = 3
fib(5) = 5
fib(6) = 8
fib(7) = 13
fib(8) = 21
fib(9) = 34
```

循环结束后，`main` 中的 `return 0` 告诉 shell 程序执行成功。

## 4. 看一眼编译器生成了什么

这一步可选。加上 `--emit-obj` 后，编译器会在链接前停下，留下本机目标文件 `hello.o`。用 `objdump` 查看反汇编结果的前 30 行。

```bash
coffee2 hello.cf -j 1 --emit-obj -o hello.o
objdump -d hello.o | sed -n '1,30p'
```

去掉管道和 `sed` 可以查看全部指令。要查看 Coffee 的中间表示（IR），给上面的 `coffee2` 命令加上 `--emit-ir`。第一代 Rust 编译器的 `--emit-llvm` 选项已移除。

## 5. 自己链接

这一步也可选。用系统的 C 编译器将第 4 步生成的 `hello.o` 链接为第二个可执行文件。只想尝试链接时，可以跳过 `objdump` 命令。

```bash
cc hello.o -o hello_again -lm
./hello_again
```

输出应与第 3 步的十行完全相同。

## 你完成了什么

你已经编译并运行了第一个 Coffee 程序。接下来可以尝试以下内容。

- [调用自己的 C 库](../how-to/link-a-c-library.md)。
- [查看编译器的命令行选项](../reference/cli.md)。
- [阅读 Coffee 语法参考](../../SYNTAX.zh-CN.md)。
