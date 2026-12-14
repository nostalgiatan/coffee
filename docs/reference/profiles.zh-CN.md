# 选择编译器构建预设

[English](profiles.md) · [Tea](tea.zh-CN.md)

在 Linux x86-64、AArch64 或 RV64 上用当前完整编译器运行 `coffee/driver/tools/build-profile.sh 编译器路径 输出目录 预设`。不同预设使用独立目录。

- `full` 生成可交叉编译的 `coffee2`。
- `native` 生成仅面向宿主 Linux CPU 的 `coffee2`。
- `target aarch64-linux` 生成在当前宿主运行、只为 Linux ARM64 输出程序的 `coffee2`。也可选 `x86_64-linux` 或 `riscv64-linux`。
- `embedded` 生成可链接进可信单线程 C 宿主的 `cfjit.o`。还需链接 [io.c](../../coffee/jit/portable/io.c) 并实现 [worker.h](../../coffee/jit/portable/worker.h) 的初始化接口。

精简驱动裁掉其他平台链接器、标量和 Wasm 路径及无用的 ARM 或 RV 生成器，仍共用部分 x86 和汇编辅助代码。用户程序的特性独立选择。CI 对照完整与精简版程序字节、原生自举、禁用目标拒绝和子进程恢复，并记录构建耗时与体积。
