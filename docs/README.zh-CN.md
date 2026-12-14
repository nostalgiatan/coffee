# Coffee 文档

[English](README.md) · 简体中文 · [Coffee](../README.zh-CN.md)

Coffee 是带 Python 式缩进语法的静态类型语言,有双向的 C 互操作。编译器是自举的:`coffee/` 目录里用 Coffee 写成,支持 x86-64、AArch64 和 RV64，另有[三个实验性 Linux 目标](architecture/targets.md),自带链接器(`cc` 只是后备),另有可沙盒的 JIT。第一代 Rust 编译器的[存档源码](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38)仍可查阅。

文档按 [Diátaxis](https://diataxis.fr) 分成四类。

## 教程

跟着做,学会基本用法。

- [写、编译并运行第一个程序](tutorials/first-program.zh-CN.md)
- [了解资源管理、JSON、类型化错误和嵌入式 JIT](../GUIDE.zh-CN.md)

## 操作指南

已经知道要做什么,查怎么做。

- [构建自举编译器](how-to/build-the-compiler.zh-CN.md)
- [使用本地版本约束和离线归档](reference/tea.zh-CN.md#版本与离线更新)
- [配置 Coffee 语言服务器](../coffee/lsp/README.zh-CN.md)
- [cfquery 流式 JSONL 查询工具](../apps/cfquery/README.md)
- [cfserver 本地 HTTP 服务](../apps/cfserver/README.zh-CN.md)
- [Windows x86-64 编译器、Tea、LSP、JIT 与嵌入示例](../coffee/platform/windows/README.zh-CN.md)
- [在 Windows 宿主链接 Coffee DLL 或静态库](../coffee/ir/tools/winembed/README.md)
- [链接 C 库](how-to/link-a-c-library.zh-CN.md)
- [逐行处理大文件和 JSONL 输入](../library/std/README.zh-CN.md#流式逐行读取)
- [生成机器码](how-to/emit-machine-code.zh-CN.md)
- [运行测试](how-to/run-the-tests.zh-CN.md)
- [采样原生和 JIT 程序](how-to/find-hot-spots.zh-CN.md)
- [添加测试](how-to/add-a-test.zh-CN.md)

## 参考

查事实。

- [命令行](reference/cli.zh-CN.md)
- [编译流水线](reference/pipeline.zh-CN.md)
- [IR](reference/ir.md)
- [x86-64 后端](reference/x86-backend.md)
- [aarch64 后端](reference/aarch64-backend.md)
- [Windows 目标](reference/windows-backend.zh-CN.md)
- [riscv64 后端](reference/riscv64-backend.md)
- [Tea 新项目](reference/tea.zh-CN.md#新项目) · [依赖锁](reference/tea.zh-CN.md#tea-lock) · [代码检查与格式化](reference/tea.zh-CN.md#tea-check-与-tea-fmt) · [离线安装标准库](reference/tea-std-install.zh-CN.md) · [本地 C 静态库](../coffee/tea/NATIVE_DEPS.md)
- [cfprof 采样选项和计数规则](reference/cfprof.zh-CN.md)
- [实验目标的可重定位对象](architecture/scalar-objects.md)
- [自举编译器语法及与第一代的差异](../SYNTAX.zh-CN.md)
- 类型存储表:[coffee/types/STORAGE.md](../coffee/types/STORAGE.md)
- 所有权规则:[coffee/own/RULES.md](../coffee/own/RULES.md)

## 说明

理解为什么。

- [总体架构与编译流程](explanation/architecture.md)
- [架构演进与推进路线](architecture/README.zh-CN.md)收录当前代码追踪、目标数据流图、并行边界、缩短 AST 生命周期的实验和验收记录。
- [编译器体积、构建耗时与原生运行基准](explanation/performance.md)

- [固定点检查与 Rust 版的退出路线](explanation/stage0.zh-CN.md)
- [所有权与释放怎么落到代码上](explanation/ownership-and-drop.zh-CN.md)
- [IR 的设计](explanation/ir-design.md)
- [机器码后端的取舍](explanation/backend-choices.md)
- [现状:缺什么、有什么问题、有哪些局限](explanation/status.md)

## 存档

历史设计、实验和分阶段验证保留当时的命令、数值与路径。临时构建目录已清理。当前操作以[构建指南](how-to/build-the-compiler.zh-CN.md)、[测试指南](how-to/run-the-tests.zh-CN.md)和[语法参考](../SYNTAX.zh-CN.md)为准。

- [docs/superpowers](superpowers):按日期记录的设计文稿和计划。
- [docs/legacy-rust](legacy-rust/README.md):Rust 版编译器的文档,停在 0.3.9。
