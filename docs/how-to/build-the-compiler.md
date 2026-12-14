# 如何构建自举编译器 `coffee2`

在 x86-64 或 aarch64 Linux 上从仓库根目录操作。需要 Bash、gzip 和常用的 GNU 命令行工具。自举本身不需要 C 编译器、Rust 或 LLVM。

## 从种子构建

使用项目磁盘上的绝对路径，切换到各包目录后仍能找到同一套工具。已有工具且只想运行测试时，跳过最后一行。

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

脚本在 `$W` 下生成 `coffee2`、`tea`、[`cflsp`](../../coffee/lsp/README.md)、`cfjit` 和 `cfprof`。同目录的辅助工具各有构建入口，按需另编，输出路径用 `-o "$W/工具名"` 指定。

| 工具 | 用途与构建说明 |
|---|---|
| `corpus` | [批量检查源码到指定前端阶段](../../coffee/driver/tools/corpus.md) |
| `gen_c_names` | [核对 libc 和 libm 的内置声明](../../coffee/sema/README.md#checking-the-bundled-signatures) |
| `cross_cases` | [用 QEMU 对照跨目标退出码](../../coffee/ir/tools/cross_cases.md) |

## 区分自举成功和种子同步

[构建脚本](../../coffee/driver/tools/build-from-seed.sh) 根据 `uname -m` 解压 `coffee/driver/seed/coffee2-x86_64.gz` 或 `coffee2-aarch64.gz`。编译器根据自身 ELF 头选择默认目标，可用 `--target=` 覆盖。

1. 种子编译当前源码得到 `gen1`，再用 `gen1` 编译出 `gen2`。两者逐字节相同时，采用 `gen1`。
2. 若不同，再用 `gen2` 编译出 `gen3`。要求 `gen2` 与 `gen3` 逐字节相同，采用 `gen2`，否则构建失败。
3. 脚本另外比较最终编译器与已提交的种子。在 x86-64 上还会用 `--target=aarch64-linux --static` 交叉编译并比较 aarch64 种子。提示 `the seed is older` 时本地构建仍可成功，[CI](../../.github/workflows/ci.yml) 的种子检查要求 `seed is current`。

仅在维护种子时执行以下命令。它会改写仓库中有差异的压缩种子，x86-64 主机检查两份，aarch64 主机只检查本机这一份。

```bash
coffee/driver/tools/build-from-seed.sh "$W" --refresh
```

刷新也要先用现有种子编译源码。若源码引入旧种子无法解析的新语法，需先用兼容源码引导出支持该语法的编译器。

## 第一代(Rust)

第一代编译器的最后一个版本保存在 Git 标签 `rust-stage0-final`。当时的构建命令是 `cargo build --release`，需要 LLVM 21.1。最初的种子由它引导出来，日常构建直接使用仓库里的种子。

## 相关

- 命令行选项:[命令行参考](../reference/cli.md)
- 为什么要比较两次:[为什么用固定点检查自举](../explanation/stage0.md)
