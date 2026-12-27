# JIT 后端的设计

`coffee2` 把源码编译成 [`.cflib` 二进制库](../reference/ir-object.md)。运行程序或按名调用插件时，`cfjit` 都从库中读取 IR，在内存中生成并链接机器码。相关设计见[沙盒的设计](sandbox-design.md)、[分层实验](jit-tiers.md)和 [worker 用法](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)。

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

两种库共用稀疏列编码的函数记录。可移植库通过索引选择导出函数及其依赖。Linux CLI、worker 和嵌入库从 `/proc/self/exe` 读取进程架构，在 QEMU 下取来宾架构。读取失败时回退到构建目标。显式指定的目标必须与实际选取的目标一致。

[运行时 v2 模块](../reference/ir-object.md)用标志字节的第 4 和第 5 位记录 CPU。生成机器码前，读取器检查操作系统、CPU、ABI、指令集配置以及全文件校验和、段边界和函数目录。通用头中的函数计数为零只表示采用运行时格式。

对没有程序入口、调用图封闭无环且签名受支持的标量模块，托管实例可在函数数目达到十个时按入口解码。首次调用、预绑定或其他模块导入该入口时，只需解码它和它调用的函数。生成代码前还要核对实际记录、签名和调用依赖，验证 IR。未选中函数的正文错误可能在首次使用时才暴露。调度和回退条件见[托管运行时](../reference/managed-runtime.md)。

`coffee/ir/src/cflib_emit.cf` 中的 `build_runtime_lib` 合并用户代码和所需运行时，裁去用不到的 `min_rt` 辅助函数。`coffee/ir/src/cflib.cf` 中的 `write_runtime_lib` 写出运行时模块，`read_cflib` 读取两种库。往返及目标系统检查见 `coffee/ir/tests/test_cflib.cf` 和 `coffee/ir/tests/test_cflib_windows.cf`。

## 生成和加载

[驱动](../../coffee/driver/src/main.cf)合并入口文件和导入的源码。源码导入只在当前文件绑定名字，详见[模块导入](../../SYNTAX.zh-CN.md#模块导入)。`-O0` 可写出未优化的运行时模块，`-O1` 在生成库时优化。`cfjit` 默认验证待生成函数的 IR。`--no-verify` 关闭这项检查，沙盒仍检查机器码。

程序以 `main` 为起点，按名调用以选定的导出为起点。生成器只为可达函数生成机器码，再用 [`image_of` 或 `image_sbx_of`](../../coffee/ir/src/image.cf) 生成原生或沙盒映像。

## 内存里的链接(Linux)

[`tea jit`](../../coffee/tea/src/cmd_jit.cf) 根据[构建输入与产物内容](../../coffee/tea/src/jit_inputs.cf)决定是否调用 `coffee2 --emit-lib=runtime` 重新生成 `.cflib`。多个独立生成的库可在加载时按导出符号链接。

[`cfjit prog.cflib --cache`](../../coffee/jit/src/main.cf) 单独检查机器码映像。它从 `/proc/self/exe` 分块读取正在运行的工具，按工具内容摘要、目标架构、原生或两种沙盒模式、IR 验证开关和整份 `.cflib`（含优化标志）计算[映像键](../../coffee/ir/src/imgfile.cf)。同一路径上的工具即使大小和修改时间都没变，内容变了也要重新生成。读不到完整工具时跳过缓存读写。`--lines` 和 `--gdb` 需要生成时的行号信息，也跳过缓存。

映像加载时，加载器先设置分段权限并解析外部符号。加载多个模块时，顺序决定同名导出的绑定。

1. 映像按页分成三段。第一段放代码、外部函数桩和 `cf_syscall`，第二段放只读数据，第三段放可写数据和桩使用的地址槽。加载器先以读写权限映射内存，复制内容并填好地址槽。随后调用 `mprotect`，把代码和桩改为可读可执行，只读数据改为只读，数据和地址槽保持可读写。早期版本整块映射为 `rwx`，现在任何时候都没有同时可写和可执行的页。
2. 调用外部函数时，代码先跳到桩。以 x86-64 为例，`jmp [rip+槽]` 跳到加载时填入槽中的地址。加载器按名称查询 `Exports` 表。宿主通过 `add` 登记函数，先加载的模块通过 `export_image` 提供导出函数，`main` 除外。遇到无法解析的名称时，加载器报告名称并终止加载。
3. **多个模块依次链接。** `cfjit main.cflib --with=a.cflib --with=b.cflib` 依次加载 `a`、`b` 和主程序。`b` 可以调用 `a` 的导出。两个 `--with` 模块都无需 `main`。同名导出以先加载的为准。

`.cim` 使用 `CIM4` 标记，保留符号表、导入表和各段的位置。命中要求版本、键、模块原文和校验和均匹配，映像布局也必须通过检查。哈希用于判断内容变化和损坏，不能保证来源可信。加载器仍按本次运行提供的模块解析导入，沙盒仍在每次执行前检查机器码。

命令行的 `--with` 加载原生模块。Linux 沙盒只能通过下文的 `--host` 调用显式登记的宿主函数。嵌入库另有模块替换和卸载接口。[Windows x86-64 预览版](../../coffee/platform/windows/README.md)复用映像和绑定逻辑，支持可信进程内调用。`cfjit.exe --worker` 另可在子进程按名称调用可信入口，区分主动退出、崩溃和超时。普通 worker 不限制文件与网络权限。Windows 的受限模式通过 Job Object 约束子进程，不能提供 Linux 沙盒的机器码验证保证。

## 给其他语言用(嵌入接口)

Linux 嵌入库与 Win64 DLL 通过 C ABI 提供固定宽度的 `int64_t` 和指针参数。调用状态、返回值和诊断分别传递。

- 实例和模块使用不复用的正整数句柄。句柄与内部槽位分离。将嵌入库源码与应用一起编译的 Coffee 宿主，无论成功还是出错都会恢复[加载配置](../../coffee/jit/src/embed_config.cf)。打包库只在初次创建时设置本机选项。每个模块单独持有名称、导入槽和导出签名，卸载时释放。旧模块仍持有的导入会阻止过早卸载提供方。关闭实例会同时解除在用和已替换模块的映射。使用直接地址的宿主必须先结束调用。
- 宿主通过 `cfjit_register(ctx, name, fn)` 注册采用 C 调用约定的函数。模块在 `.cfc` 声明函数后按名导入，例如 `from lib import twice of c`。调用 libc 时同样写作 `from libc import write of c`。
- 加载模块时，用 `cfjit_load` 传入内存中的 `.cflib` 字节。接口声明见 [cfjit.h](../../coffee/jit/include/cfjit.h) 和 [cfjit.cfc](../../coffee/jit/include/cfjit.cfc)。
- 普通替换以模块为单位。`cfjit_replace` 先链接新模块，再改写其他模块中指向旧模块的调用槽。旧模块保持映射。宿主确认不再使用旧地址后，调用 `cfjit_unload` 卸载。
- Linux、macOS 和 Windows 上的 `cfjit_swap` 在一次操作中原子地重绑定所有导入方，包括已替换但仍保留的模块，返回新句柄前解除旧映射。宿主必须先停用涉及模块的裸地址。存在活动调用、正在修改实例或尚有任务未回收时返回 -6。两种替换都要求导入符号保持 ABI，失败时旧模块和绑定不变。
- [打包脚本](../../coffee/jit/tools/build-lib.sh)生成 `libcfjit.so`、`libcfjit.a` 和供 Coffee 静态链接的 `cfjit.o`，并复制两种宿主声明。`--pic` 隐藏内部符号，打包时再用 `objcopy --localize-hidden` 将它们改为局部绑定，避免与宿主的同名函数冲突。没有 `main` 的库靠函数 `cf_init` 给模块级变量赋初值。

### 从宿主调用插件

Linux 和 Windows x86-64 的 C 宿主可以用 `cfjit_call_i64v` 和 `cfjit_call_void` 调用可信模块。不同实例可以同时执行。同一实例内，[调用图分析](../../coffee/jit/src/parallel.cf)允许无状态整数代码和显式声明为线程安全、可重入的宿主回调重叠执行。涉及内存访问的入口通常要求独占。打包后的 Coffee 静态宿主可用 `cfjit_map_i64` 并行运行无回调的纯整数入口。

进入回调前会释放注册表锁。活动调用会保留所用的映射，托管替换可在旧调用结束前发布新版本。`cfjit_close` 成功返回 0，句柄失效返回 -1，忙时返回 -6。可信调用会保留对全局变量的修改，插件崩溃也会影响宿主。详见[生命周期测试](../../coffee/jit/ISOLATION.md)。

Linux 单线程宿主可按名[隔离调用](../../coffee/jit/ISOLATION.md)。两组接口均在子进程中核对入口签名并执行，接收 0 到 8 个 i64 参数。下表的 `*_isolated` 接口同步等待，没有超时。函数返回调用状态，只有成功时才写入整数结果。

| 调用方式 | i64 结果 | void 入口 |
| --- | --- | --- |
| 调用已加载的导出 | `cfjit_call_i64v_isolated` | `cfjit_call_void_isolated` |
| 在子进程加载并调用新导出 | `cfjit_run_i64v_isolated` | `cfjit_run_void_isolated` |

单线程父进程还可以通过 [submit、wait 和 cancel](../../coffee/jit/src/jobs.cf) 管理已加载入口的快照任务。父进程的 `cfjit_replace` 和 `cfjit_unload` 不影响子进程，等待时可以指定超时。`cfjit_swap` 和关闭实例要等所有任务回收。多线程宿主可以用 `cfjit_run` 选择 `CFJIT_WORKER` 或 `CFJIT_SANDBOX`。也可以从命令行启动[独立 worker](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)，一次调用一个模块的指定入口。

```text
cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cflib ENTRY i64|void RESULT [ARG ...]
```

传入 0 到 8 个十进制有符号 i64 参数。`RESULT` 必须是私有目录中尚不存在的路径，只在正常退出且状态为 0 时读取结果文件。可选超时为 1 到 2147483647 毫秒，省略时持续等待。超时返回 124，worker 只终止并回收直接子进程，不发布结果。普通进程继承宿主权限。沙盒按名调用禁用访客标准流，拒绝宿主导入。该模式将策略拒绝报告为 -8，命令行退出码为 18。沙盒调用的 `--mem=N` 只限制访客堆。

普通上下文允许底层 FFI 通过 `cfjit_unsafe_sym` 取得裸地址。宿主需要自行核对签名，并在 `cfjit_swap`、卸载模块或释放上下文前停止使用这些地址。直接调用可能终止宿主进程。托管上下文不提供裸地址。

### 沙箱里的宿主调用

沙盒中的指针是线性内存偏移，宿主函数需要进程中的实际地址。宿主必须先登记函数和签名，让调用经过检查并转换指针的跳板。

运行 `cfjit prog.cflib --sandbox --with=lib.cflib --host=名字=签名` 时，`--with` 模块里的 `c def` 以原生代码在沙盒外执行。`--host` 指定其中一个可供沙盒调用的函数。沙盒模块用 `.cfc` 和 `from ... import ... of c` 声明并导入它。未登记的名称会触发错误 "calls 'x', which is not a host function"。

[宿主调用签名](../../coffee/jit/src/hostcall.cf)用冒号分隔参数和结果。这个方向是沙盒调用宿主，最多 6 个参数，与上面的插件入口限制不同。

| 字母 | 意思 |
|---|---|
| `i` | 整数，原样传 |
| `p` | 线性内存里的指针。后面必须跟 `l` |
| `l` | 前一个指针处的字节数 |
| 结果 `i` / `v` / `p` | 整数 / 无 / 指针（线性内存里的地址变回偏移，别的地址变 0） |

加载器按架构生成跳板（`host_tramp_x86`、`host_tramp_a64` 或 `host_tramp_rv`）。跳板取指针偏移的低 32 位，检查起点和长度是否落在线性内存范围内。通过后加上区域基址，按 C 调用约定执行宿主函数。越界触发陷阱，退出码为 139。

映像尾部为每个导入预留一个入口，[`sbx_entry_stride()`](../../coffee/ir/src/image.cf) 在 x86-64 和 AArch64 上返回 16 字节，在 RV64 上返回 32 字节。加载器把跳板地址写进入口的槽中，按对应步长登记允许调用的入口。

`cfjit_register` 用于原生模块。沙盒程序通过 `--host` 指定宿主函数，按名沙盒调用拒绝宿主导入。宿主函数在沙盒的栈上运行，栈溢出撞到保护页时进程以 134 结束。
