# JIT 后端的设计

`coffee2` 把源码编译成 [`.cflib` 二进制库](../reference/ir-object.md)。`cfjit` 读入 IR，在内存中生成并链接机器码。运行程序和按名调用插件共用这个后端。参见[沙盒的设计](sandbox-design.md)、[分层实验](jit-tiers.md)和 [worker 用法](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)。

## 目标和边界

Linux 上的 `cfjit` 可以独立运行程序，无需前端、外部链接器或 libc。两种库都用 CFL2，读取器根据文件头选择解码方式。只接受当前格式，旧版产物需用匹配的编译器重新生成。

| 生成命令 | 用途 |
|---|---|
| `coffee2 -j 1 prog.cf --emit-lib=runtime -o prog.cflib` | 生成 `prog.cflib`，供 `cfjit prog.cflib` 调用 `main`。也可生成不带 `main` 的插件。运行时必须匹配目标操作系统、CPU、ABI 和指令集配置 |
| `coffee2 -j 1 scale.cf --emit-lib` | 生成[便携库](../architecture/cflib.md) `scale.cflib`。支持自包含的整数和布尔运算及受限整数借用，至少导出一个 `c def`，由使用方选择机器码目标 |

可移植库默认生成 `prog.cflib`，运行时库默认生成 `prog.runtime.<cpu>-<os>.cflib`。用 `-o` 可以指定原有文件名。

## 为什么是独立模块

早期设计阶段的组件体积（当时静态编译器 `.text` 共 731 KB）。当前可执行文件大小见[性能实测](performance.md)。

| 部分 | 字节 |
|---|---|
| lower | 146660 |
| gen + asm + elf | 80914 |
| types | 76369 |
| rt | 76218 |
| IR 核心 | 63152 |
| opt | 61438 |
| driver | 59519 |
| sema | 56099 |
| own | 33721 |
| ld | 26693 |
| parser | 25708 |
| lexer | 15370 |

当时估算，独立 JIT 只需 IR 核心、opt、gen、asm 和加载器，约 180 KB。带上前端则需 530 KB。`coffee/jit/` 通过 `-I` 引用 `coffee/ir/src`，与编译器共用 IR 读写和代码生成。

## CFL2 模块

通用头共 12 字节，整数均为小端无符号 32 位值。

| 文件偏移 | 字段 |
|---|---|
| 0 | 四字节魔数 `CFL2` |
| 4 | 从偏移 8 到文件末尾的 FNV-1a 校验和，包含紧随其后的函数数目 |
| 8 | 便携函数总数。正数表示便携库，零表示运行时模块 |

两种库共用稀疏列编码的函数记录。便携库通过索引选取导出函数和它依赖的函数。Linux CLI、worker 和嵌入库读取 `/proc/self/exe` 中的进程架构，QEMU 下使用客体架构。无法读取时回退到构建目标，显式目标必须匹配。所有[运行时 v2 模块](../reference/ir-object.md)都在标志位 4–5 记录 CPU。生成机器码前检查操作系统、CPU、ABI 和指令集配置。读取器核对全文件校验和、段边界和函数目录。托管实例可按入口和有向依赖解码符合条件的标量模块。每个选中的函数都要核对记录、签名和依赖并验证 IR，细节见[托管运行时](../reference/managed-runtime.md)。通用头的零只表示使用运行时格式。

`coffee/ir/src/cflib_emit.cf` 中的 `build_runtime_lib` 合并用户代码和所需运行时，裁去用不到的 `min_rt` 辅助函数。`coffee/ir/src/cflib.cf` 中的 `write_runtime_lib` 写出运行时模块，`read_cflib` 读取两种库。往返及目标系统检查见 `coffee/ir/tests/test_cflib.cf` 和 `coffee/ir/tests/test_cflib_windows.cf`。

## 生成和加载

[驱动](../../coffee/driver/src/main.cf)合并入口文件和导入的源码。源码导入只在当前文件绑定名字，详见[模块导入](../../SYNTAX.zh-CN.md#模块导入)。`-O0` 可写出未优化的运行时模块，`-O1` 在生成库时优化。`cfjit` 默认验证待生成函数的 IR。`--no-verify` 关闭这项检查，沙盒仍检查机器码。

程序以 `main` 为起点，按名调用以选定的导出为起点。生成器只为可达函数生成机器码，再用 [`image_of` 或 `image_sbx_of`](../../coffee/ir/src/image.cf) 生成原生或沙盒映像。

## 内存里的链接(Linux)

[`tea jit`](../../coffee/tea/src/cmd_jit.cf) 根据[构建输入与产物内容](../../coffee/tea/src/jit_inputs.cf)决定是否调用 `coffee2 --emit-lib=runtime` 重新生成 `.cflib`。多个独立生成的库可在加载时按导出符号链接。

[`cfjit prog.cflib --cache`](../../coffee/jit/src/main.cf) 单独检查机器码映像。它从 `/proc/self/exe` 分块读取正在运行的工具，按工具内容摘要、目标架构、原生或两种沙盒模式、IR 验证开关和整份 `.cflib`（含优化标志）计算[映像键](../../coffee/ir/src/imgfile.cf)。同一路径上的工具即使大小和修改时间都没变，内容变了也要重新生成。读不到完整工具时跳过缓存读写。`--lines` 和 `--gdb` 需要生成时的行号信息，也跳过缓存。

加载器现在做三件事,而不只是复制:

1. **按页分段并设权限。** 映像布局是 代码、外部函数的桩、`cf_syscall` | 只读数据 | 数据、桩用的槽,每段从页边界开始。先以读写映射,拷入,填槽,然后 `mprotect`:代码和桩改成读加执行,只读数据改成只读,数据和槽保持读写。任何时候都没有可写又可执行的页。(以前是一块 `rwx`。)
2. **按名字解析外部函数。** 模块里不是自己定义的函数,调用经过一个桩(`jmp [rip+槽]`),槽在加载时填上地址。地址来自 `Exports`:一张名字到地址的表,宿主可以往里放函数(`add`),先加载的模块导出的函数也放进去(`export_image`,`main` 除外)。解析不了的名字使加载失败,并报出名字。
3. **多个模块依次链接。** `cfjit main.cflib --with=a.cflib --with=b.cflib` 依次加载 `a`、`b` 和主程序。`b` 可以调用 `a` 的导出。两个 `--with` 模块都无需 `main`。同名导出以先加载的为准。

`.cim` 使用 `CIM4` 标记，保留符号表、导入表和各段的位置。命中要求版本、键、模块原文和校验和均匹配，映像布局也必须通过检查。哈希用于判断内容变化和损坏，不能保证来源可信。加载器仍按本次运行提供的模块解析导入，沙盒仍在每次执行前检查机器码。

命令行的 `--with` 加载原生模块。沙盒只能通过下文的 `--host` 调用显式登记的宿主函数。嵌入库另有模块替换和卸载接口。[Windows x86-64 预览版](../../coffee/platform/windows/README.md)复用镜像和绑定逻辑，支持可信进程内调用。`cfjit.exe --worker` 另可在子进程按名称调用可信入口，区分主动退出、崩溃和超时，不限制文件与网络权限。

## 给其他语言用(嵌入接口)

Linux 嵌入库与 Win64 DLL 通过 C ABI 提供固定宽度的 `int64_t` 和指针参数。调用状态、返回值和诊断分别传递。

- **实例与资源**。实例和模块使用不复用的正整数句柄，句柄与内部槽位分离。同源码 Coffee 宿主在正常与错误出口恢复[加载配置](../../coffee/jit/src/embed_config.cf)。打包库只在初次创建时设置本机选项。每个模块单独持有名称、导入槽和导出签名，卸载时释放。旧模块仍持有的导入会阻止过早卸载提供方。关闭实例会同时解除在用和已替换模块的映射。使用直接地址的宿主必须先结束调用。
- **宿主函数**通过 `cfjit_register(ctx, name, fn)` 注册，使用 C 调用约定。模块在 `.cfc` 声明函数后按名导入，例如 `from lib import twice of c`。调用 libc 时同样写作 `from libc import write of c`。
- **载入**时用 `cfjit_load` 传入内存中的 `.cflib` 字节。接口声明见 [cfjit.h](../../coffee/jit/include/cfjit.h) 和 [cfjit.cfc](../../coffee/jit/include/cfjit.cfc)。
- **替换**以模块为单位。`cfjit_replace` 先链接新模块，再改写其他模块中指向旧模块的调用槽。旧模块保持映射，宿主确认不再使用旧地址后，调用 `cfjit_unload` 卸载。
- **替换并回收**。Linux 的 `cfjit_swap` 在一次操作中原子地重绑定所有导入方，包括已替换但仍保留的模块，返回新句柄前解除旧映射。宿主必须先停用涉及模块的裸地址。存在活动调用、正在修改实例或尚有任务未回收时返回 -6。两种替换都要求导入符号保持 ABI，失败时旧模块和绑定不变。
- **库的形式**。[打包脚本](../../coffee/jit/tools/build-lib.sh)生成 `libcfjit.so`、`libcfjit.a` 和供 Coffee 静态链接的 `cfjit.o`，并复制两种宿主声明。`--pic` 隐藏内部符号，打包时再用 `objcopy --localize-hidden` 将它们改为局部绑定，避免与宿主的同名函数冲突。没有 `main` 的库靠函数 `cf_init` 给模块级变量赋初值。

### 从宿主调用插件

Linux 和 Windows x86-64 的 C 宿主可以通过 `cfjit_call_i64v` 和 `cfjit_call_void` 调用可信模块。不同实例可同时执行。同实例内，[调用图分析](../../coffee/jit/src/parallel.cf)允许无状态整数代码和显式声明为线程安全、可重入的宿主回调重叠，内存访问等保守独占。打包后的 Coffee 静态宿主可用 `cfjit_map_i64` 并行运行无回调的纯整数入口。进入回调前释放注册表锁，并保持上下文忙状态，阻止卸载、重绑定和关闭。`cfjit_close` 成功返回 0，失效句柄返回 -1，忙时返回 -6。可信调用保留全局变量的修改，插件崩溃会影响宿主。详见[生命周期测试](../../coffee/jit/ISOLATION.md)。

Linux 单线程宿主可按名[隔离调用](../../coffee/jit/ISOLATION.md)。两组接口均在子进程中核对入口签名并执行，接收 0–8 个 i64 参数。下表的 `*_isolated` 接口同步等待，没有超时。函数返回调用状态，只有成功时才写入整数结果。

| 调用方式 | i64 结果 | void 入口 |
| --- | --- | --- |
| 调用已加载的导出 | `cfjit_call_i64v_isolated` | `cfjit_call_void_isolated` |
| 在子进程加载并调用新导出 | `cfjit_run_i64v_isolated` | `cfjit_run_void_isolated` |

单线程父进程还可以通过 [submit、wait 和 cancel](../../coffee/jit/src/jobs.cf) 管理已加载入口的快照任务。父进程的 `cfjit_replace` 和 `cfjit_unload` 不影响子进程，等待时可以指定超时。`cfjit_swap` 和关闭实例要等所有任务回收。多线程宿主可以用 `cfjit_run` 选择 `CFJIT_WORKER` 或 `CFJIT_SANDBOX`。也可以从命令行启动[独立 worker](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)，一次调用一个模块的指定入口。

```text
cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cflib ENTRY i64|void RESULT [ARG ...]
```

传入 0–8 个十进制有符号 i64 参数。`RESULT` 必须是私有目录中尚不存在的路径，只在正常退出且状态为 0 时读取结果文件。可选超时为 1–2147483647 毫秒，省略时持续等待。超时返回 124，worker 只终止并回收直接子进程，不发布结果。普通进程继承宿主权限。沙盒按名调用禁用访客标准流，拒绝宿主导入。该模式将策略拒绝报告为 -8，命令行退出码为 18。沙盒调用的 `--mem=N` 只限制访客堆。

底层 FFI 可用 `cfjit_unsafe_sym` 取裸地址。宿主需自行核对签名，且必须在 `cfjit_swap`、卸载模块或释放上下文前停止使用相关地址。直接调用可能终止宿主进程。

### 沙箱里的宿主调用

沙箱代码不能随便调模块外的函数:沙箱里的指针是线性内存里的偏移,宿主函数拿到的却是真地址。放开的办法是登记:每个宿主函数带一个签名,沙箱调用它时经过一个跳板。命令行是 `cfjit prog.cflib --sandbox --with=lib.cflib --host=名字=签名`:`--with` 的模块里的 `c def` 是宿主函数(原生代码,不在沙箱里),`--host` 把其中的一个提供给沙箱。沙箱模块像调 C 函数一样声明和使用它(`.cfc` 加 `from ... import ... of c`);没有登记的名字仍然拒绝运行("calls 'x', which is not a host function")。

[宿主调用签名](../../coffee/jit/src/hostcall.cf)用冒号分隔参数和结果。这个方向是沙盒调用宿主，最多 6 个参数，与上面的插件入口限制不同。

| 字母 | 意思 |
|---|---|
| `i` | 整数,原样传 |
| `p` | 线性内存里的指针;后面必须跟 `l` |
| `l` | 前一个指针处的字节数 |
| 结果 `i` / `v` / `p` | 整数 / 无 / 指针(线性内存里的地址变回偏移,别的地址变 0) |

加载器按架构生成跳板（`host_tramp_x86`、`host_tramp_a64` 或 `host_tramp_rv`）。跳板取指针偏移的低 32 位，检查起点和长度是否落在线性内存范围内。通过后加上区域基址，按 C 调用约定执行宿主函数。越界触发陷阱，退出码为 139。

映像尾部为每个导入预留一个入口，[`sbx_entry_stride()`](../../coffee/ir/src/image.cf) 在 x86-64 和 AArch64 上返回 16 字节，在 RV64 上返回 32 字节。加载器把跳板地址写进入口的槽中，按对应步长登记允许调用的入口。

`cfjit_register` 用于原生模块。沙盒程序通过 `--host` 指定宿主函数，按名沙盒调用拒绝宿主导入。宿主函数在沙盒的栈上运行，栈溢出撞到保护页时进程以 134 结束。
