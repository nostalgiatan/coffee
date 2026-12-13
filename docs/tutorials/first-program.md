# 教程:写、编译并运行第一个 Coffee 程序

这篇教程带你从一个空目录开始,写一个会打印斐波那契数的程序,把它编译成可执行文件并运行,最后换一种方式生成机器码再运行一次。大约需要十分钟。

在 Linux 上先按[构建编译器](../how-to/build-the-compiler.md) 准备 `coffee2`。查看指令和手动链接是可选步骤，需要 `objdump` 和系统的 `cc`。

## 1. 写程序

从仓库根目录进入项目磁盘上的示例目录。

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$W" TMP="$W" TEMP="$W"
mkdir -p "$W/first-program"
cd "$W/first-program"
```

在这里创建 `hello.cf`。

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

第一行从 libc 导入 `write`，内置运行时也提供这个函数。`def` 定义函数，`-> int` 指定返回类型。Coffee 用缩进表示块。`0..10` 包含 0，不含 10。每轮循环用格式化字符串生成一行，再用 `write` 把 `len(line)` 个字节写入标准输出（文件描述符 1）。`main` 的返回值就是进程的退出码。

## 2. 编译

```bash
coffee2 hello.cf -o hello
```

没有任何输出就是成功了。目录里多了一个可执行文件 `hello`。

## 3. 运行

```bash
./hello
```

你会看到从 `fib(0) = 0` 到 `fib(9) = 34` 的十行输出。

## 4. 看一眼编译器生成了什么

编译器直接生成目标平台的机器码。加上 `--emit-obj`,它停在目标文件这一步:

```bash
coffee2 hello.cf --emit-obj -o hello.o
objdump -d hello.o | head -30
```

这里显示反汇编的开头。去掉 `| head -30` 可以查看全部指令。

> 历史说明：第一代 Rust/LLVM 编译器用 `--emit-llvm` 输出以 `declare` 和函数定义为主的 `.ll` 文件。现行 `coffee2` 已移除该选项，可用 `coffee2 hello.cf --emit-ir --emit-obj -o hello.o` 查看 Coffee 自己的 IR。

## 5. 自己链接

`--emit-obj` 写出的目标文件可以自己链接:

```bash
cc hello.o -o hello_again -lm
./hello_again
```

输出和刚才一样。`coffee2` 也可以使用自带的链接器。

## 你完成了什么

你写了一个 Coffee 程序,用 `coffee2` 编译并运行了它,也看过它生成的目标文件和机器指令。

接下来可以:

- 让程序调用你自己的 C 库,见 [链接 C 库](../how-to/link-a-c-library.md)。
- 查看 `coffee2` 的全部选项,见 [命令行参考](../reference/cli.md)。
- 想知道语言的全部语法,见仓库根目录的 [SYNTAX.md](../../SYNTAX.md)。
