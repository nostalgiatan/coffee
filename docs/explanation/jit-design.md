# JIT 后端的设计

> **现行实现**　前半篇保留早期设计和阶段计划。模块生成、缓存和链接以[内存里的链接](#内存里的链接linux)为准。调用插件见[嵌入接口](#给其他语言用嵌入接口)和 [worker 用法](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)。

状态:设计稿;格式、生成、加载和在内存里的链接已实现(链接见文末的「内存里的链接」)。格式细节见 [IR 对象格式参考](../reference/ir-object.md),沙盒见 [沙盒的设计](sandbox-design.md),分层和预处理见 [JIT 的分层、热替换和预处理](jit-tiers.md)。没有解释器,JIT 是唯一的沙盒执行器。

## 目标和边界

长期目标是体积最小的嵌入式 JIT。它不是编译器里的一个模式,而是一个独立的后端模块:读入 IR,优化,生成机器码,放进内存,跳过去执行。没有前端,没有链接器,没有 libc。

边界是我们自己划的,所以没有 ABI 问题:

- 调用方和被调用方都是同一个 IR 模块里的函数,调用约定只在模块内部有效。
- 运行时是 `rt/src/min.cf`,同样以 IR 的形式进入模块,和用户函数一起生成。
- 程序要调用外部 C 库(`.cfc`)时,v1 不走 JIT,回到普通构建。动态加载需要 `dlopen`,这与"无依赖"相悖。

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

JIT 只需要 IR 核心、opt、gen、asm 和一个加载器,约 180 KB;带上前端要 530 KB。把前端留在编译器里,JIT 通过序列化的 IR 与它对接,体积差三倍。这也决定了分工:前端产出 IR 对象,JIT 消费它。

源文件不复制。`coffee/jit/` 用 `-I` 引用 `ir/src`,自己只有格式读写、加载器和入口。

## 三块东西

```
前端 (coffee2 --emit-cir)  →  .cir  →  cfjit (读取、优化、生成、加载、运行)
                                  ↑
                             tea 管理缓存和调度
```

1. **IR 对象格式(.cir)。** `Lib` 已经把函数存成列,`save`/`restore` 在内存里做了一半工作。.cir 把同样的列写到磁盘,外加名字表、表示表、字符串和全局变量。格式是我们自己的二进制结构,不借用 ELF。
2. **后端模块 `cfjit`。** 读 .cir,可选地跑 `module_opt`,调用 `Gen`,得到平铺的代码和重定位表,交给加载器。
3. **加载器。** 一次 `mmap`,按 `.text | .rodata | .data` 布局,按重定位表就地修补,把页改成可执行,跳到入口。

`tea` 控制 JIT 模式:它决定 .cir 要不要重做(源文件内容哈希),调用 `coffee2 --emit-cir` 和 `cfjit`,并把参数、退出码传回。`tea` 本身不变大,它只是多了一个子命令。

## .cir 里存什么,不存什么

存:

- `Lib` 每个函数的列 `op rep ty a b c aux nx pv uses fwd blk`。
- 基本块 `bfirst blast pfirst plast npar`、边 `efrom eto eargs eargn`、常量池 `pool`。
- 函数表:返回表示、名字号、每函数的名字(`nm`)。
- `Names`(调用目标)、`Reps`(聚合表示)、字符串字节 `sbytes`、全局变量(名字、大小)。

不存(读入时重置):值编号表 `vn`、`attrs`、`f_fx`、`f_done`、`ext_slot`。派生数据一律不入盘,否则格式要跟着优化器的内部结构变。

编码:每列按函数分块,值用 zigzag 加 LEB128。小整数占一个字节;`nx`、`pv`、`blk` 这类相邻值差很小的列按相对前一项的差编码。预计体积是原列(每值 8 字节)的 1/5 到 1/6。

存优化前还是优化后:头里有一个标志。优化后的 IR 载入更快(只剩 gen),优化前的 IR 可以在 JIT 里按热度决定优化多少。v1 两者都支持,默认存优化后的。

## 生成和加载

`Gen` 现在把代码写进 `Asm.c`,重定位记在 `rl_at/rl_sym/rl_ty/rl_add`,符号在 `Obj`,最后 `write_elf` 打包。JIT 需要另一个出口 `image()`:

- 不写 ELF 头、符号表、`.rela.text`,直接给出平铺的 text、rodata、data 和重定位表。
- 重定位只有 `PC32` 和 `PLT32` 两种,目标是模块内的函数、`.rodata` 或 `.data`。三段放在同一块映射里,距离远小于 2 GB,所以修补就是 `target - (site + 4) + addend`,不需要跳板。
- 外部符号只剩运行时里没有、又被调用的名字。v1 里集合为空;模块的符号都能在映射内解析,解析不了就是加载错误。

加载器步骤:

1. `mmap` 读写页,大小为三段之和,段首按 16 字节对齐。
2. 拷入三段,逐条修补重定位。
3. `mprotect` 把 text 段改成读加执行,rodata 只读,data 保持读写。
4. 以 `main` 的地址为入口。没有 `main` 的模块(库)返回符号查询接口。

`min.cf` 的运行时用 `syscall` 直接实现分配、输出和退出,所以不需要任何宿主函数。

## 增量和热加载

.cir 与源文件一一对应(和 `--incremental` 的 `.o` 同粒度),键是内容哈希和所依赖接口的哈希,规则与 `driver/src/incr.cf` 一致。热加载时 `tea` 只重做变化的 .cir,`cfjit` 把变化的函数重新生成到新映射,旧函数留着直到没有调用。v1 不做,但格式和加载器接口(函数按名字号寻址)为它留了位置。

## 阶段

1. **格式(已完成)。** `coffee/ir/src/cir.cf`:`write_cir(lw) -> Txt` 和 `read_cir(bytes) -> Module`,单元测试做往返:前端产出 → 写 → 读 → 生成,与直接生成的机器码逐字节相同。
2. **出口(已完成,`ir/src/image.cf`)。** `Gen.image()` 和重定位表导出,测试与 `write_elf` 的内容一致。
3. **加载器与入口。** `coffee/jit/`:`cfjit file.cir args`,先用 `mmap` 加 `mprotect` 直接跑 `compat` 里的程序,用输出和退出码对照普通构建。
4. **tea。** `tea jit file.cf`:调度 `coffee2 --emit-cir`、缓存、`cfjit`。
5. **体积和速度。** 记录 `cfjit` 的 .text 大小、冷启动时间(读取加生成),与 `coffee2 + ld + 执行` 对比。

每个阶段独立提交,每步都过 11 个测试集和不动点检查。

## 已知风险

- `Gen` 里有对 `Obj` 的直接引用(`o.sym`、`define`)。`image()` 要么复用这些表再导出,要么抽出一个更小的接口;倾向前者,改动最小。
- 早期方案考虑默认关闭 `verify` 和 `ir_dump` 以减少开销。根据[启动测量](jit-tiers.md)，当前 `cfjit` 默认开启 IR 验证，只有 `--no-verify` 会关闭它。沙盒的机器码检查始终开启。
- 读 .cir 必须拒绝坏输入(长度、索引越界),因为 JIT 是在执行它读到的东西。格式里放了每节长度和一个校验和,读入时先验证再用。

## 内存里的链接(Linux)

[驱动](../../coffee/driver/src/main.cf)把入口文件和导入的源码合并，[连同运行时](../../coffee/ir/src/cirgen.cf)生成一个 `.cir`。源码导入只在当前文件绑定名字，详见[模块导入](../../SYNTAX.md#模块导入)。独立生成的多个 `.cir` 可在加载时按导出符号链接。

[`tea jit`](../../coffee/tea/src/cmd_jit.cf) 根据[构建输入与产物内容](../../coffee/tea/src/jit_inputs.cf)决定是否重新生成 `.cir`。[格式读写接口](../../coffee/ir/src/cir.cf)中，`write_cir(&lw, flags)` 返回 `Txt`，`read_cir(&t, &mut lw)` 把模块读入 `lw`，成功返回 0。原生和沙盒映像分别由 [`image_of` 和 `image_sbx_of`](../../coffee/ir/src/image.cf) 生成。

[`cfjit --cache`](../../coffee/jit/src/main.cf) 单独检查机器码映像。它从 `/proc/self/exe` 分块读取正在运行的工具，按工具内容摘要、目标架构、原生或两种沙盒模式、IR 验证开关和整份 `.cir`（含优化标志）计算[映像键](../../coffee/ir/src/imgfile.cf)。同一路径上的工具即使大小和修改时间都没变，内容变了也要重新生成。读不到完整工具时跳过缓存读写。`--lines` 和 `--gdb` 需要生成时的行号信息，也跳过缓存。

加载器现在做三件事,而不只是复制:

1. **按页分段并设权限。** 映像布局是 代码、外部函数的桩、`cf_syscall` | 只读数据 | 数据、桩用的槽,每段从页边界开始。先以读写映射,拷入,填槽,然后 `mprotect`:代码和桩改成读加执行,只读数据改成只读,数据和槽保持读写。任何时候都没有可写又可执行的页。(以前是一块 `rwx`。)
2. **按名字解析外部函数。** 模块里不是自己定义的函数,调用经过一个桩(`jmp [rip+槽]`),槽在加载时填上地址。地址来自 `Exports`:一张名字到地址的表,宿主可以往里放函数(`add`),先加载的模块导出的函数也放进去(`export_image`,`main` 除外)。解析不了的名字使加载失败,并报出名字。
3. **多个模块依次链接。** `cfjit main.cir --with=a.cir --with=b.cir`:先按顺序加载 `a`、`b`,后者可以调用前者,最后加载 `main`。模块不需要 `main`。同名的导出,先加载的留下。

`.cim` 使用 `CIM3` 标记，保留符号表、导入表和各段的位置。旧的 `CIM2` 缺少工具和验证设置的约束，读取时直接判为未命中。命中要求版本、键和文件校验和均匹配。哈希用于判断内容变化和损坏，不能保证来源可信。加载器仍按本次运行提供的模块解析导入，沙盒仍在每次执行前检查机器码。

命令行的 `--with` 加载原生模块。沙盒只能通过下文的 `--host` 调用显式登记的宿主函数。嵌入库另有模块替换和卸载接口。当前仍不支持单个函数热替换、跨模块共享数据符号或在 macOS 上加载。[Windows x86-64 预览版](../../coffee/platform/windows/README.md)复用镜像和绑定逻辑，支持可信进程内调用。`cfjit.exe --worker` 另可在子进程按名称调用可信入口，区分主动退出、崩溃和超时，不限制文件与网络权限。

## 给其他语言用(嵌入接口)

Linux 嵌入库与 Win64 DLL 通过 C ABI 提供固定宽度的 `int64_t` 和指针参数。调用状态、返回值和诊断分别传递。

- **实例与资源**。实例和模块使用不复用的正整数句柄，句柄与内部槽位分离。同源码 Coffee 宿主在正常与错误出口恢复[加载配置](../../coffee/jit/src/embed_config.cf)。打包库只在初次创建时设置本机选项。每个模块单独持有名称、导入槽和导出签名，卸载时释放。旧模块仍持有的导入会阻止过早卸载提供方。关闭实例会同时解除在用和已替换模块的映射。使用直接地址的宿主必须先结束调用。
- **宿主函数**通过 `cfjit_register(ctx, name, fn)` 注册，使用 C 调用约定。模块在 `.cfc` 声明函数后按名导入，例如 `from lib import twice of c`。调用 libc 时同样写作 `from libc import write of c`。
- **载入**时用 `cfjit_load` 传入内存中的 `.cir` 字节。接口声明见 [cfjit.h](../../coffee/jit/include/cfjit.h) 和 [cfjit.cfc](../../coffee/jit/include/cfjit.cfc)。
- **替换**以模块为单位。`cfjit_replace` 先链接新模块，再改写其他模块中指向旧模块的调用槽。旧模块保持映射，宿主确认其中没有代码在执行后，调用 `cfjit_unload` 卸载。
- **库的形式**。[打包脚本](../../coffee/jit/tools/build-lib.sh)生成 `libcfjit.so`、`libcfjit.a` 和供 Coffee 静态链接的 `cfjit.o`，并复制两种宿主声明。`--pic` 隐藏内部符号，打包时再用 `objcopy --localize-hidden` 将它们改为局部绑定，避免与宿主的同名函数冲突。没有 `main` 的库靠函数 `cf_init` 给模块级变量赋初值。

### 从宿主调用插件

Linux 和 Windows x86-64 的 C 宿主可以通过 `cfjit_call_i64v` 和 `cfjit_call_void` 调用可信模块。不同实例可同时执行。同实例内，[调用图分析](../../coffee/jit/src/parallel.cf)允许无状态整数代码和显式声明为线程安全、可重入的宿主回调重叠，内存访问等保守独占。打包后的 Coffee 静态宿主可用 `cfjit_map_i64` 并行运行无回调的纯整数入口。进入回调前释放注册表锁，并保持上下文忙状态，阻止卸载、重绑定和关闭。`cfjit_close` 成功返回 0，失效句柄返回 -1，忙时返回 -6。可信调用保留全局变量的修改，插件崩溃会影响宿主。详见[生命周期测试](../../coffee/jit/ISOLATION.md)。

Linux 单线程宿主可按名[隔离调用](../../coffee/jit/ISOLATION.md)。两组接口均在子进程中核对入口签名并执行，接收 0–8 个 i64 参数。下表的 `*_isolated` 接口同步等待，没有超时。函数返回调用状态，只有成功时才写入整数结果。

| 调用方式 | i64 结果 | void 入口 |
| --- | --- | --- |
| 调用已加载的导出 | `cfjit_call_i64v_isolated` | `cfjit_call_void_isolated` |
| 在子进程加载并调用新导出 | `cfjit_run_i64v_isolated` | `cfjit_run_void_isolated` |

单线程父进程还可以通过 [submit、wait 和 cancel](../../coffee/jit/src/jobs.cf) 管理已加载入口的快照任务。父进程替换和卸载不影响子进程，等待时可以指定超时。多线程宿主可以用 `cfjit_run` 选择 `CFJIT_WORKER` 或 `CFJIT_SANDBOX`。也可以从命令行启动[独立 worker](../../coffee/jit/README.md#calling-an-export-from-a-multithreaded-host)，一次调用一个模块的指定入口。

```text
cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cir ENTRY i64|void RESULT [ARG ...]
```

传入 0–8 个十进制有符号 i64 参数。`RESULT` 必须是私有目录中尚不存在的路径，只在正常退出且状态为 0 时读取结果文件。可选超时为 1–2147483647 毫秒，省略时持续等待。超时返回 124，worker 只终止并回收直接子进程，不发布结果。普通进程继承宿主权限。沙盒按名调用禁用访客标准流，拒绝宿主导入。该模式将策略拒绝报告为 -8，命令行退出码为 18。沙盒调用的 `--mem=N` 只限制访客堆。

底层 FFI 可用 `cfjit_unsafe_sym` 取裸地址。宿主需自行核对签名，且必须在卸载模块或释放上下文前停止使用模块地址。直接调用可能终止宿主进程。

### 沙箱里的宿主调用

沙箱代码不能随便调模块外的函数:沙箱里的指针是线性内存里的偏移,宿主函数拿到的却是真地址。放开的办法是登记:每个宿主函数带一个签名,沙箱调用它时经过一个跳板。命令行是 `cfjit prog.cir --sandbox --with=lib.cir --host=名字=签名`:`--with` 的模块里的 `c def` 是宿主函数(原生代码,不在沙箱里),`--host` 把其中的一个提供给沙箱。沙箱模块像调 C 函数一样声明和使用它(`.cfc` 加 `from ... import ... of c`);没有登记的名字仍然拒绝运行("calls 'x', which is not a host function")。

[宿主调用签名](../../coffee/jit/src/hostcall.cf)用冒号分隔参数和结果。这个方向是沙盒调用宿主，最多 6 个参数，与上面的插件入口限制不同。

| 字母 | 意思 |
|---|---|
| `i` | 整数,原样传 |
| `p` | 线性内存里的指针;后面必须跟 `l` |
| `l` | 前一个指针处的字节数 |
| 结果 `i` / `v` / `p` | 整数 / 无 / 指针(线性内存里的地址变回偏移,别的地址变 0) |

加载器按架构生成跳板（`host_tramp_x86`、`host_tramp_a64` 或 `host_tramp_rv`）。跳板取指针偏移的低 32 位，检查起点和长度是否落在线性内存范围内。通过后加上区域基址，按 C 调用约定执行宿主函数。越界触发陷阱，退出码为 139。

映像尾部为每个导入预留一个入口，[`sbx_entry_stride()`](../../coffee/ir/src/image.cf) 在 x86-64 和 AArch64 上返回 16 字节，在 RV64 上返回 32 字节。加载器把跳板地址写进入口的槽中，按对应步长登记允许调用的入口。

没做的:`s`(以 NUL 结尾的字符串;检查要扫描,等有宿主要求)、浮点参数、把函数登记给库(`cfjit_register` 只管非沙箱模块;库的接口以后再接)、宿主函数在沙箱的栈上跑,栈溢出会撞到保护页(进程以 134 结束,不是陷阱)。
