# 为什么用固定点检查自举,以及第一代为什么退出

[English](stage0.md)

第一代 Coffee 编译器用 Rust 编写，通过 LLVM 生成代码。第二代编译器用 Coffee 编写，可以编译自身的源码。目前仓库只保留了 `coffee/` 下的自举编译器，第一代的最后一个版本见[存档源码](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38)。

## 固定点检查在证明什么

现在从仓库根目录运行 `coffee/driver/tools/build-from-seed.sh target/coffee-seed`。[构建脚本](../../coffee/driver/tools/build-from-seed.sh)按宿主架构从 [seed 目录](../../coffee/driver/seed/)解压 x86-64 或 AArch64 静态可执行文件，构建过程无需系统 C 编译器、Rust 或 LLVM。

种子经[模块库](../architecture/modular-bootstrap.md)生成 `coffee2-modular`，再由它整编出 `gen1`。两种布局独立，字节比较从整编开始。`gen1` 用同一份源码生成 `gen2`。脚本逐字节比较两者。如果不同，就再编译一轮，要求 `gen2` 和 `gen3` 相同。通过后把相同的一对中的前者复制为 `target/coffee-seed/coffee2`。

固定点检查可以发现连续两次自举生成的程序有何差异。如果两代编译器对同一语法结构犯了相同的错，输出仍可能一致，因此还需要独立的正确性测试。

## 第一代怎么退出的

1. 冻结。第一代只修阻碍构建和测试的问题，不加新功能。
2. 提交种子。当时在 `coffee/driver/seed/` 保存固定点的目标文件，构建脚本用它和系统的 `cc` 构建第二代，摆脱对 Rust 和 LLVM 的依赖。
3. 补齐工具。测试运行器和构建工具（`tea`）用 Coffee 写成。第一代集成测试里适用于编译器的部分移植到 `coffee/compat`（1023 个用例）。
4. 归档。第一代的源码、测试和 `Cargo.toml` 从主目录删除，打上标签 `rust-stage0-final`。

## 第一代有而现在没有的功能

这些没有迁移，需要时要在第二代或 `tea` 里重新做：

- `[dependencies.c_libraries]` 的依赖图和自动生成。当前可以用 `-c` 从头文件生成 `.cfc`，用 `--have-c` 从 `c def` 导出 `.h`，见[链接 C 库](../how-to/link-a-c-library.zh-CN.md)。
- 包依赖仍需在本地提供。旧版的 `coffee fetch`、`[dependencies.packages]` 和内嵌标准库没有迁移。[`tea std install`](../reference/tea-std-install.zh-CN.md)要求显式提供本地源码和新目录。现在由 [Tea](../reference/tea.zh-CN.md) 在 `coffee.toml` 的 `[dependencies]` 中声明本地包，也能用 `-I` 或 `include` 指定搜索目录。标准库还会尝试当前目录下的 `library/std/src`。未绑定的 `print(...)` 可触发按需加载，其他名字按[模块导入规则](../../SYNTAX.zh-CN.md#模块导入)显式导入。
- 编译器的 `--static-lib`、`--jit`、`--emit-llvm` / `--emit-bc`、`--emit-ast`、`--show-memory` 没有迁移。[`tea jit`](../reference/tea.zh-CN.md#tea-jit) 用 `coffee2 --emit-lib=runtime` 生成面向目标系统的 `.cflib`，再交给 `cfjit` 执行。用 `--emit-lib` 可以把自包含的整数函数打包成[可移植库](../architecture/cflib.zh-CN.md)。可移植库和运行时库的默认文件名分别为 `foo.cflib` 和 `foo.runtime.<cpu>-<os>.cflib`，库类型由 CFL2 文件头标识。
- 运行时陷阱：算术溢出和除零不再检查（越界下标仍然陷阱）。
- `coffee run` / `coffee test` 的项目模式：由 `tea run` / `tea test` / `tea build` 代替。

## 相关

- 操作步骤：[构建编译器](../how-to/build-the-compiler.zh-CN.md)
