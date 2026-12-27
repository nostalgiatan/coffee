# 选择编译器构建预设

[English](profiles.md) · [Tea](tea.zh-CN.md)

在 Linux x86-64、AArch64 或 RV64 上，先准备好当前版本的完整编译器，再运行 `coffee/driver/tools/build-profile.sh 编译器路径 输出目录 预设`。每个预设使用单独的输出目录。

- `full` 生成可交叉编译的 `coffee2`。
- `native` 生成仅面向宿主 Linux CPU 的 `coffee2`。
- `target aarch64-linux` 生成在当前宿主运行、只为 Linux ARM64 输出程序的 `coffee2`。也可选 `x86_64-linux` 或 `riscv64-linux`。
- `embedded` 生成可链接进可信单线程 C 宿主的 `cfjit.o`。还需链接 [io.c](../../coffee/jit/portable/io.c) 并实现 [worker.h](../../coffee/jit/portable/worker.h) 的初始化接口。

PIC 是位置无关代码（Position-Independent Code），允许代码在不同加载地址运行。`.o` 是可重定位的链接输入，仍有符号和重定位记录。Coffee 在 ELF 上使用 `--pic` 时还会隐藏内部定义，保留 `c def` 导出。适合的对象既能链接进程序，也能放入静态归档或构成共享库。加载器不能把这个 `.o` 当成成品共享库打开。

`embedded` 对象的 `cfjit_caps()` 目前返回 100，其中包含快照和任务标志，但该对象没有导出对应的隔离调用和异步任务接口。子进程调用使用 `cfjit_portable_run`。[build-lib.sh](../../coffee/jit/tools/build-lib.sh) 生成的同名对象有另一组导出符号。

早期测得 Linux x86-64 的 `cfjit.o` 为 2,388,424 字节。早期使用 2,021,856 字节的对象时，链接时用 `--gc-sections` 剔除未使用的节后，[示例宿主](../../coffee/jit/portable/host.c)为 336,752 字节。该数字包含宿主程序，不含外部共享库。见[验收记录](../architecture/validation.md#library-bindings)与[原生库设计](../architecture/cflib.zh-CN.md)。

精简驱动裁掉其他平台链接器、标量和 Wasm 路径及无用的 ARM 或 RV 生成器，仍共用部分 x86 和汇编辅助代码。用户程序的特性独立选择。CI 对照完整与精简版程序字节、原生自举、禁用目标拒绝和子进程恢复，并记录构建耗时与体积。
