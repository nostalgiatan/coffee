# Coffee 文档

[English](README.md) · 简体中文 · [Coffee](../README.zh-CN.md)

Coffee 用缩进划分代码块，在运行前检查类型。你可以在 Coffee 中调用 C 函数，也可以把 Coffee 函数导出给 C 程序。

`coffee/` 里的编译器用 Coffee 编写，支持 x86-64、AArch64、RV64 和[三个实验性 Linux 目标](architecture/targets.md)。程序可以用内置链接器或 `cc` 链接。JIT 运行时可以启用沙盒。第一代 Rust 编译器的[源码](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38)已存档。

文档按 [Diátaxis](https://diataxis.fr) 分为教程、操作指南、参考和设计说明。六篇操作指南都有中英文版。

## 教程

- [写、编译并运行第一个程序](tutorials/first-program.zh-CN.md)
- [了解资源管理、JSON、类型化错误和嵌入式 JIT](../GUIDE.zh-CN.md)

## 操作指南

- [选择并验证 Linux、macOS 或 Windows SDK](../GUIDE.zh-CN.md#下载与验证)
- [使用 macOS 工具并嵌入可信 JIT 模块](../coffee/platform/macos/sdk/README.md)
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

- [v0.13.0 发布说明与迁移步骤](releases/v0.13.0.zh-CN.md)
- [dev3 平台验收与性能数据](reference/dev3-platform.zh-CN.md)
- [CFL2 文件类型、目标命名和校验](reference/ir-object.md) · [JSON 检查结果](reference/ir-object.md#read-a-machine-readable-inventory)
- [托管 JIT、runtime v2 迁移和首次调用开销（0.13 开发分支）](reference/managed-runtime.md)
- [短生命周期上下文与 FFI 直接调用实测](reference/managed-runtime.md#short-lived-contexts-and-direct-calls)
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
- [类型存储表（coffee/types/STORAGE.md）](../coffee/types/STORAGE.md)
- [所有权规则（coffee/own/RULES.md）](../coffee/own/RULES.md)

## 说明

- [总体架构与编译流程](explanation/architecture.md)
- [编译器架构](architecture/README.zh-CN.md)说明数据如何流动、哪些步骤可以并行，以及提前释放 AST 的实验结果。
- [编译器体积、构建耗时与原生运行基准](explanation/performance.md)
- [固定点检查和 Rust 编译器的退役过程](explanation/stage0.zh-CN.md)
- [所有权与释放怎么落到代码上](explanation/ownership-and-drop.zh-CN.md)
- [IR 的设计](explanation/ir-design.md)
- [机器码后端的取舍](explanation/backend-choices.md)
- [项目现状、已知问题和限制](explanation/status.md)

## 存档

Git 历史保留了[当时的计划](https://github.com/nostalgiatan/coffee/tree/0b888a57f230a9f639a94f7155e855bb46ba3d5d/docs/superpowers)和[Rust 0.3.9 文档](https://github.com/nostalgiatan/coffee/tree/0b888a57f230a9f639a94f7155e855bb46ba3d5d/docs/legacy-rust)中的旧命令和测量记录。当前操作见[构建指南](how-to/build-the-compiler.zh-CN.md)、[测试指南](how-to/run-the-tests.zh-CN.md)和[语法参考](../SYNTAX.zh-CN.md)。
