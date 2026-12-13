# 嵌入式 JIT 隔离执行验证

下文记录 2026-12-12 的独立验证。2026-12-13 集成后，Linux x86-64 上的 9 个 JIT 测试文件全部通过，包括隔离调用和现有嵌入接口。

## 审计和改动

- 原有 `cfjit_sym` 交出裸地址。直接调用时，插件运行在宿主线程上。当前 IR 将越界降为退出 1，`panic(message)` 先写 stderr，再走相同的退出路径。旧调用方式仍有退出宿主的风险。
- [embed.cf](src/embed.cf) 在加载时记录导出函数的 IR 参数和返回值，按宿主 ELF 选择后端，RV64 开启 PC 相对寻址。原加载、替换入口会拒绝空指针或非正长度。旧 ABI 的签名不变。
- [isolated.cf](src/isolated.cf) 提供 `cfjit_call_i64_isolated` 和 `cfjit_run_i64_isolated`。前者调用已加载的函数，后者将解码、生成、链接、调用都放在子进程里。两者仅支持单个 64 位整数参数和整数返回值。状态码见 [README](README.md#returning-plugin-failures-to-the-host)。
- 父进程只等待本次 fork 的 PID，遇 EINTR 重试，最后解除回复页映射。子进程正常返回后才写入完成标记，因此 `exit(0)` 也会报告失败。子进程通过 `_exit` 结束，私有映射随进程释放。只有成功时才写结果。
- [cfjit.cfc](include/cfjit.cfc) 是 Coffee 接口声明，[cfjit.h](include/cfjit.h) 只补充 ABI 声明和说明。新增实现、测试与夹具均用 Coffee。入参在调用期间借用，不接管宿主缓冲区，无需迁移为 `take`。测试源码中没有写入 `self` 的方法。

## 验证证据

以 `git archive HEAD` 的 `ebaf777f4de4faba80dd89901298ef059dc229cd` 为底，在 `target/parallel/jit5/current` 覆盖当时工作区的 JIT、driver、IR、ld、lexer、own、parser、sema 和 types 源码。证据对应这个快照，未包含之后的自动 `mut self` 迁移。临时文件、TMPDIR、TMP 和 TEMP 均在项目持久盘 `target/parallel/jit5` 下。

用 `target/v5/stage3` 的同哈希副本 `bin/coffee2` 编译当次静态 `bin/cfjit`，两个程序优先从该目录解析。编译器 SHA-256 为 `5302632f2a9d579a419162c40879888acc8f71269d217c5cd17937b7fcc367bf`。使用 `target/v4/final/tea`，在快照的 `coffee/jit` 运行 `tea test --compiler "$TMPDIR/bin/coffee2" -j 1`。新增测试内的编译也指定 `-j 1`。

**9/9 通过**。以下路径相对 `target/parallel/jit5`。

| 证据 | 结果 |
|---|---|
| `current-suite.log` | test_embed、test_hostcall、test_isolated、test_jit_rv、test_link、test_sandbox、test_sandbox_a64、test_sandbox_base、test_sandbox_rv 全部通过 |
| `current/coffee/jit/target/test/<测试名>/` | 每个测试均有 compile.log、run.log 和内容为 0 的 status |
| `current/coffee/jit/target/test/test_isolated/run.log` | x86-64 原生、qemu-aarch64、qemu-riscv64 三个独立宿主均通过，每种环境两条真实 panic 输出 |
| `current/coffee/jit/target/test/test_embed/em.out` | 既有 C 静态库和 Python 动态库回归通过，最后一次输出为 ok |

[测试驱动](tests/test_isolated.cf) 用内置链接器把 PIC 对象与独立 [Coffee 宿主](tests/isolated/host.cf) 链接。宿主对 [插件](tests/isolated/plugin.cf) 分别执行一次性加载调用和已加载调用，两条路径都触发真实 panic。随后验证同一宿主和上下文还能调用成功、替换、加载 [第二个模块](tests/isolated/next.cf) 并卸载。宿主完成回收检查并释放上下文后才返回约定值 73，提前退出 0 也会让测试失败。

其他覆盖包括损坏的 CIR、错误签名、宿主注册别名、数据符号、无效参数、错误缓冲区边界、越界、退出 0 和 42、信号 9、负数和零返回、私有全局变量写入隔离，以及捕获 `NegativeInput` 后按应用约定返回 -27。后者的 API 调用状态为成功。

## 适用边界

- 仅在单线程 Linux 宿主中使用。需要可读的 `/proc/self/exe`、可等待的子进程、适合 fork 后运行的回调。没有超时或权限限制。恶意代码、死循环和资源耗尽仍需外部措施。
- 私有堆、全局变量和回调状态的更改不会写回宿主。继承的描述符、显式共享映射和外部副作用可能持续。进程隔离不提供共享内存调用语义。
- panic 文本留在 stderr。返回码 -4 和退出状态 1 无法区分 panic、越界和显式退出 1。应用的类型化错误需在插件入口内处理。
- ARM64 和 RV64 仅验证 Linux 用户态 QEMU，未验证真机和非 4 KiB 页。未注入 fork、mmap、wait4 失败或 EINTR，未测多线程、非 Linux 或跨进程资源耗尽。
