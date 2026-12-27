# 如何构建自举编译器 `coffee2`

[English](build-the-compiler.md)

在 x86-64 或 AArch64 Linux 上，可以用仓库里的静态链接版 Coffee 编译器自举。这个起始编译器称为“种子”。用它构建工具链无需安装 C 编译器、Rust 或 LLVM。请准备 Bash、gzip、GNU coreutils 和 `cmp`。Linux 驱动从 `/proc/self/cmdline` 读取命令行参数。

## 从种子构建

在仓库根目录打开 Bash。[构建脚本](../../coffee/driver/tools/build-from-seed.sh)逐项传递搜索目录。自举时仓库和输出路径都可包含空格及中文。

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

使用项目磁盘上的绝对路径，切换目录后仍能找到同一套工具和临时目录。在新终端里复用已有构建时，只需执行前三行。

脚本在 `$W` 下生成 `coffee2`、`tea`、[`cflsp`](../../coffee/lsp/README.zh-CN.md)、`cfjit` 和 `cfprof`。现在可以试着[编写并运行第一个程序](../tutorials/first-program.zh-CN.md)。

下列辅助工具可按需单独编译。用 `-o "$W/工具名"` 指定输出路径即可放在 `coffee2` 旁边。

| 工具 | 用途与构建说明 |
| --- | --- |
| `corpus` | [批量检查源码到指定前端阶段](../../coffee/driver/tools/corpus.md) |
| `gen_c_names` | [核对 libc 和 libm 的内置声明](../../coffee/sema/README.md#checking-the-bundled-signatures) |
| `cross_cases` | [用 QEMU 对照跨目标退出码](../../coffee/ir/tools/cross_cases.md) |

## 区分自举成功和种子同步

脚本根据 `uname -m` 从[种子目录](../../coffee/driver/seed/)选择 `coffee2-x86_64.gz` 或 `coffee2-aarch64.gz` 并解压。编译器根据自身 ELF 头选择默认目标，可用 `--target=TARGET` 覆盖。

**日常修改编译器**时，可重复执行 `coffee/driver/tools/build-from-seed.sh "$W" --modules-only`，用 `compiler-units` 缓存更新 `$W/coffee2-modular`。该模式跳过固定点验证、工具安装和种子刷新。

**编译器能否复现自身？** 完整构建先经[模块化自举](../architecture/modular-bootstrap.md)生成 `coffee2-modular`，再用同一份源码最多整编三代，要求相邻两代逐字节相同。

1. `coffee2-modular` 编译出 `gen1`，再用 `gen1` 编译出 `gen2`。若两者相同，脚本将 `gen1` 复制为 `coffee2`。
2. 若不同，再用 `gen2` 编译出 `gen3`。若后两者相同，脚本将 `gen2` 复制为 `coffee2`。否则构建失败，提示 `no fixed point: gen2 and gen3 differ`。

**已提交的种子是否同步？** 脚本将生成的编译器与解压后的种子比较。在 x86-64 上，还会用 `--target=aarch64-linux --static` 交叉编译并核对 AArch64 种子。在 AArch64 上只检查本机种子。

- `seed is current` 表示检查的种子全部匹配。CI 要求出现这条消息。
- `the seed is older` 表示至少一份种子有差异。本地构建成功后仍可使用。

仅在维护种子时运行 `coffee/driver/tools/build-from-seed.sh "$W" --refresh`。这条命令会改写有差异的压缩种子。刷新仍需用现有种子编译源码。若旧种子无法解析新语法，先用兼容源码构建出支持该语法的编译器并更新种子，再在编译器源码中使用新语法。

## 第一代(Rust)

第一代 Rust 编译器的最后一个版本见[存档源码](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38)。当时的构建命令是 `cargo build --release`，需要 LLVM 21.1。最初的种子由它引导出来，日常构建直接使用仓库里的种子。

## 相关

- [编译器命令行选项](../reference/cli.zh-CN.md)
- [为什么用固定点检查自举](../explanation/stage0.zh-CN.md)
