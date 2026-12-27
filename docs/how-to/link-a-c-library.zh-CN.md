# 如何让 Coffee 程序调用自己的 C 库

[English](link-a-c-library.md)

在 Linux 上编译一个 C 函数，再从 Coffee 调用它，检查返回值是否为输入的两倍。先按[构建指南](build-the-compiler.zh-CN.md) 设置 `PATH` 和临时目录。在项目磁盘的空目录里创建 `greet.c`。

```c
int twice(int x) { return x * 2; }
```

若已有 `.cfc` 及其配套的 `.o` 或 `.a`，可直接按 [Tea 的本地静态库说明](../../coffee/tea/NATIVE_DEPS.md)设置依赖。命令行可用 `-I 路径/greet.cfc` 指定一对文件。

## 写 `.cfc` 文件

Coffee 导入时读取 `.cfc` 声明。每个函数一行，类型用 Coffee 的写法。在 `greet.c` 旁边创建 `greet.cfc`。

```coffee
c def twice(x: int(4)+) -> int(4)+:
```

`int(4)+` 是 4 字节有符号整数,对应 C 的 `int`。

如果已有声明 `int twice(int x);` 的 `greet.h`，也可以用下面的命令代替手写。

```bash
coffee2 -c greet.h
```

写出 `greet.cfc`。生成器把头文件当文本读(不预处理,不跟 `#include`),结构体变成不透明的 `type 名: object`,写不出的函数留成 `# skipped` 注释,生成后看一眼再用。没有头文件就手写(格式见 `library/cfc/libc.cfc`)。

反过来,Coffee 写的库要给 C 调用:`coffee2 --have-c lib.cf --emit-obj` 写出 `lib.h`(只含带函数体的 `c def`),再 `cc main.c lib.cf.o`。

## 放在编译器找得到的位置

驱动依次查找导入文件所在目录、各个 `-I` 目录，再按同一顺序查找这些目录的 `lib/` 子目录。

把库文件和 `greet.cfc` 放在同一目录。用系统工具链链接时，驱动会加上该目录对应的 `-L`、rpath 和 `-lgreet`。

## 在程序里使用

在同一目录创建 `use_c.cf`。

```coffee
from libc import write of c
from greet import twice of c

def main() -> int:
    let value = twice(21)
    let line = f"{value}\n"
    write(1, line, len(line))
    return 0
```

## 编译并运行

```bash
cc -shared -fPIC -o libgreet.so greet.c
coffee2 use_c.cf -o use_c
./use_c
```

输出 `42`。

## 用内置链接器静态链接

将 `greet.o` 或 `libgreet.a` 放在 `.cfc` 同一目录。下面只用 C 编译器生成对象，链接交给 `cfld`。

```bash
cc -c greet.c -o greet.o
coffee2 use_c.cf --static -o use_static
./use_static
```

三个 Linux 目标都能自动尝试静态链接，前提是所有外部库都有目标文件或归档，导入也不要求宿主 C 库。`--static` 请求静态链接。若程序也符合自动静态链接条件，静态链接失败后驱动仍可能回退到动态链接。要为本例指定静态输入并禁止回退，可加 `-I greet.cfc`。交叉编译时，C 对象也要匹配目标，例如 `clang --target=riscv64-linux-gnu -ffreestanding -O1 -c greet.c -o greet.o` 配合 `coffee2 use_c.cf --target=riscv64-linux --static -o use.rv64`。回调等示例见 [test_static_lib.cf](../../coffee/driver/tests/test_static_lib.cf)。

## 选择动态链接

只有共享库或需要 `printf` 等内置运行时以外的函数时，通常由系统 `cc` 链接。可用 `--dynamic` 跳过自动静态链接。交叉构建时驱动不会自动选择 Linux 交叉版 `cc`，可先 `--emit-obj` 再用目标工具链链接。

库只有 `.so`,或要用 glibc 的其余部分(`printf`、`sqrt`)时,内置链接器也能做动态链接(仅 x86-64 Linux):机器上没有 `cc` 时自动用,有 `cc` 时加 `--no-cc` 强制。它写出带 `PT_INTERP`、`DT_NEEDED` 的可执行文件,每个导入函数有一个跳转桩和一个 GOT 槽,加载时全部绑定(`BIND_NOW`);入口调用 `__libc_start_main`。`.so` 按 `.cfc` 所在目录、再按系统库目录找(`libz.so`、`libz.so.1` 等),只有真正用到的库才进 `DT_NEEDED`;`.cfc` 所在目录写进 `DT_RUNPATH`(绝对路径),运行时不用设 `LD_LIBRARY_PATH`。

C 对象里直接读库里的变量(`stdout`、`environ`,非 PIC 代码的 `R_X86_64_PC32`)用复制重定位:变量拷到程序的 .bss,同一位置的别名(`environ` 和 `__environ`)共用一份,并在动态符号表里导出,库内部也绑到这份拷贝。`--incremental` 同样走这两条路径。

内置动态链接只支持 x86-64 Linux，不支持 TLS 符号（`R_X86_64_GOTTPOFF`）和显式符号版本，按默认版本绑定。C 里的 `errno` 经 `__errno_location()`，不受影响。回归用例见 [test_dynamic_nocc.cf](../../coffee/driver/tests/test_dynamic_nocc.cf)。历史验证中，用 `--no-cc` 链接的编译器也能编出相同的字节。

## 注意

- 同名函数在 libc 或 libm 的内置表里已经有时,保留内置表的签名。
- 找不到库文件时，通常在链接阶段报错。显式传入 `-I greet.cfc` 时，驱动会提前检查配套的目标文件或归档。

## 相关

- 所有选项:[命令行参考](../reference/cli.zh-CN.md)
