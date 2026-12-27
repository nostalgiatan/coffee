# 运行时按目标分开

在 Linux 上，`--static` 程序使用内置的最小 C 运行库。各架构共用内存分配和字符串处理代码，系统调用由目标层实现。

## 现在的布局

- [coffee/rt/src/min.cf](../../coffee/rt/src/min.cf) 提供堆管理、内存操作、字符串和数值转换等公共函数。
- x86-64 使用 [os_linux_x86_64.cf](../../coffee/rt/src/os_linux_x86_64.cf)。AArch64 和 RV64 共用 [os_linux_aarch64.cf](../../coffee/rt/src/os_linux_aarch64.cf) 中的 Linux 通用系统调用表。
- [coffee/rt/gen.sh](../../coffee/rt/gen.sh) 按 `# @split` 拆分源码，生成 [coffee/ir/src/minrt.cf](../../coffee/ir/src/minrt.cf)。[`min_rt_text()`](../../coffee/ir/src/target.cf) 把目标的 `cf_mmap` 插到公共状态变量之后，把其余系统函数接到公共代码末尾。

## 一个系统要提供的函数

目标层用 `cf_mmap(n)` 映射清零的内存，用 `cf_environ()` 取得进程环境。它还提供 `write`、`exit`、`open`、`read`、`close`、`remove`、`access`、`getcwd`、`chmod`、`clock_gettime`、`fork`、`waitpid`、`execve`、`_exit`、`fflush` 和 `system`。

aarch64 Linux 使用通用系统调用表。表中没有 `open`、`fork`、`unlink`，对应操作用 `openat`/`unlinkat`/`faccessat`/`fchmodat`（目录取 `AT_FDCWD`，即 -100）和 `clone`（标志取 `SIGCHLD`）实现。`exit` 使用 `exit_group`（94）。

## `cf_syscall`

内置 `syscall(n, a, b, c, d, e, f)` 编成对 `cf_syscall` 的调用。[链接器](../../coffee/ld/src/link.cf)和 [IR 目标层](../../coffee/ir/src/target.cf)共用 [coffee/ir/src/stub.cf](../../coffee/ir/src/stub.cf) 的 `syscall_stub_for`，按架构把 C 调用参数搬进系统调用寄存器。x86-64 用 `syscall`，AArch64 用 `svc #0`，RV64 用 `ecall`。

## Linux 目标与沙盒

- riscv64：同 aarch64 用通用系统调用表和 `os_linux_aarch64.cf`。`cfld` 认机器号 243 和 `R_RISCV_*` 重定位，补 riscv64 的 `_start`，见 [riscv64 后端参考](../reference/riscv64-backend.md)。
- aarch64：已经可以链接和运行（`cfld` 认机器号 183 和 `R_AARCH64_*` 重定位，补 aarch64 的 `_start`），见 [aarch64 后端参考](../reference/aarch64-backend.md)。
- [沙盒映像](../../coffee/ir/src/image.cf)在三种架构上都使用受限的 `cf_syscall`，仅支持退出、堆映射和经授权的读写。其他调用返回 `-ENOSYS`。

## Windows

> **现状**　[Windows 目标](../reference/windows-backend.md)已有 Win64 编译器、COFF 输出和[进程内 JIT 加载器](../../coffee/platform/windows/image_host.cf)。[PE 链接器](../../coffee/ld/src/pe.cf)可直接生成控制台程序，完整开发工具包构建仍需 MinGW-w64。驱动拒绝 `--static`。以下保留最初的移植计划。

Windows 没有稳定的系统调用号，程序必须通过 `kernel32.dll` 的导出函数（`VirtualAlloc`、`WriteFile`、`ReadFile`、`CreateFileW`、`ExitProcess` 等）和系统打交道。所以一个 Windows 目标要的东西比加一个 Linux 架构多：

1. **可执行文件格式**：`cfld` 要写 PE/COFF，有导入表，要读 COFF 目标文件（或让后端直接写 COFF）。
2. **调用约定**：Win64 的整数参数在 `rcx rdx r8 r9`，调用者留 32 字节影子空间，`rsi`/`rdi`/`xmm6`..`xmm15` 由被调用者保存。`g_do_call` 和寄存器描述（`target_x86.cf` 里的池、调用者保存的槽数、写掩码）都要有 Windows 版本。
3. **运行时**：`os_windows_x86_64.cf` 用导入的函数实现上面那组名字。`min.cf` 不用改。`fork`/`waitpid`/`execve`/`system` 在 Windows 上要换成 `CreateProcess` 一类的实现，或者先不提供。
4. **`syscall` 内置**：Windows 没有，用到的程序在这个目标上是编译错误。

这四项互相依赖，适合在 aarch64 后端之后作为一个单独的工作。
