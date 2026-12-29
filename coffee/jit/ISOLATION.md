# 嵌入式 JIT 隔离执行验证

Windows x64 的异步任务在等待超时或取消时会终止并回收隔离进程树，超时返回 -7，结果缓冲区保持不变。已进入宿主的回调仍须自行返回。需要独立于宿主回调的时限时，请用 `cfjit_run` 启动新的工作进程。

[Windows 预览版](../platform/windows/README.md)的 `cfjit.exe --worker` 只接受可信模块。它通过[进程适配](windows/process.c)启动一次性子进程，检查退出状态，成功后才创建结果文件。超时时，父进程会终止直接子进程并等待它退出。这个模式不限制系统权限，DLL 也不导出该入口。见 [Win64 用例](tests/win64/worker_test.cf)。

Linux 支持嵌入式进程隔离、快照和沙盒。[进程内调用](src/trusted.cf)与这些接口共用签名检查和调度逻辑，但模块崩溃可能终止宿主。[Linux 加载器](src/image_host.cf)负责页面权限和映射回收。

## 多实例与资源回收

每个实例独立保存注册、模块和导出。从 [C 宿主](tests/embed_test.c)可看到同名函数在两个上下文内分别绑定。上下文和模块句柄都是不透明正整数，宿主应保存返回值。库在进程内复用存储槽，句柄在库的本次生命周期中单调分配，耗尽后拒绝创建。卸载会释放该模块的名称、导入导出和映射，关闭实例同时处理已替换但未卸载的旧模块。旧模块即使没有公开入口，也保留对其他模块的依赖。

Linux 宿主可在两种[模块替换方式](README.md#replacing-a-module)中选择。`cfjit_replace` 保留旧映射，宿主可在最后一次使用结束后调用 `cfjit_unload`。`cfjit_swap` 要求宿主先停用所有受影响模块的裸地址。它原子地重绑定所有导入方（含已替换但尚未卸载的模块），在返回新句柄前解除旧映射。成功后旧句柄立即失效，失败则保留旧模块及原绑定。两种方式都要求导入名称的 ABI 保持一致。

在单线程 Linux 宿主中运行[压力测试](tools/bench-embed.sh)。从仓库根目录执行下面的命令。需要本机工具、C 编译器、`ar`、`objcopy` 和可读的 `/proc/self/smaps_rollup`。

```sh
coffee/jit/tools/bench-embed.sh target/coffee-seed 100
```

[C 宿主](tests/embed_churn.c)针对四种负载各启一个进程，每批 100 次，共十批。第一列为模式，随后是累计次数、批内每次平均微秒、映射条数、虚拟内存和 RSS，内存单位为 KiB。采样在计时区间外进行。

- `unload` 复用一个上下文，每次装入、调用并卸载模块。`close` 每次创建上下文，带着已加载的模块关闭。
- `replace` 保留调用方，交替加载两个提供方并卸载旧版本。`rollback` 每次尝试缺少所需函数的候选，要求返回 -5，并核对调用链和导出未变。
- 比较预热后的第 100 次和第 1,000 次，查看中间各批是否持续增长。[验收记录](../../docs/architecture/validation.md)另用映射和分配跟踪检查实际回收。操作系统与分配器会保留部分物理页，RSS 单项不能证明泄漏。

另起一个动态链接的宿主测量 `hot`。读取 `.cflib` 后分别计时首次创建、加载和可信按名调用，单位为微秒。随后用同一个实例执行十批，每批 100,000 次 `compute(i)`，每次校验结果等于 `i + 1`。每行耗时为该批次每次调用的平均微秒数，包含签名检查和实例保护。该测量不含进程启动、动态库装载及文件读取。

最后用[静态 Coffee 客户端](tools/bench_map.cf)测量批处理。每组 4,096 项，每项执行 [20,000 次整数递推](tools/map_work.cf)。1、2、4、8 线程轮换顺序，各五次。单调时钟覆盖分配结果缓冲区、启动、计算、等待、复制和回收，不含加载及逐项 AOT 校验。实测见[验收记录](../../docs/architecture/validation.md)。

`chain` 使用独立的托管实例，依次装载三个模块。每次按名调用 `outer(i)`，经 `run` 到达 `compute`，核对结果为 `2 * (i + 1) + 3`。启动的装载时间包含三个模块。该测试衡量单线程调用和依赖保护成本，并发语义由[替换测试](tests/test_embed_swap.cf)单独验证。

## 同进程并发和关闭

Linux 多线程宿主用 `-pthread` 链接 `libcfjit.a` 或 `libcfjit.so`。只对可信模块使用 `cfjit_call_i64v` 和 `cfjit_call_void`。插件在当前线程执行，保留私有写入，也可能终止宿主。禁止取消线程或跨调用跳转。每次重叠调用都要使用独立的可写结果与诊断缓冲区。

[并发测试](tests/embed_threads.c)让两个实例通过同名导出进入不同回调，两个回调都到达后才允许返回。[同实例测试](tests/embed_shared.c)让两个线程同时进入同一个回调。加载时按[整数操作和调用图](src/parallel.cf)给入口分类。无状态入口和经过 `cfjit_register_parallel` 声明的线程安全、可重入回调允许并发。普通回调、跨模块调用、递归和内存操作保留独占。执行时不持有注册表锁。最后一个调用结束前，冲突的调用、注册、加载、替换或关闭返回 -6，卸载返回 -2，`cfjit_free` 不执行关闭。使用 `cfjit_close` 确认关闭成功。裸地址不受跟踪，宿主负责在解除映射前停止使用。

[静态 Coffee 宿主](tests/isolated/map.cf)通过 `cfjit_map_i64` 对一元纯整数函数做批处理，同进程最多 16 个线程，包含协调线程。其他线程不分配内存、不接触注册表或宿主回调。独立的 `cfjit.o` 使用 Linux 线程入口和带保护页的私有栈，只有协调线程能调用管理接口。POSIX 库使用 pthread。[测试](tests/embed_map.c)覆盖同实例与跨实例重叠、原位计算、非法入口，以及创建第二个线程失败后等待第一个线程并保留原输出。

从仓库根目录复验，确保 `coffee2` 和 `tea` 已在 PATH。下列 Valgrind 检查可按需运行。关闭 glibc 线程栈缓存的原因见[验收记录](../../docs/architecture/validation.md)。

```sh
(cd coffee/jit && tea test -j 1 tests/test_embed.cf tests/test_parallel.cf tests/test_isolated.cf tests/test_worker.cf)
cd coffee/jit/target/test/test_embed
valgrind --tool=helgrind --error-exitcode=97 ./shared_calls ema1.cflib emb.cflib ema2.cflib embad.cflib emz.cflib
GLIBC_TUNABLES=glibc.pthread.stack_cache_size=0 valgrind --tool=helgrind --error-exitcode=97 ./embed_map emz.cflib ema1.cflib
valgrind --leak-check=full --error-exitcode=97 ./embed_map emz.cflib ema1.cflib
```

下文的 `target/v*` 是早期临时验证路径，最终工具放在 `target/coffee-seed`。

## 已加载模块的异步任务

单线程 Linux 父进程可以用 [`cfjit_submit_i64v` 与 `cfjit_submit_void`](src/jobs.cf) 提交已加载入口。每个任务持有提交时的独立进程快照和一页回复。父进程可以继续提交、调用 `cfjit_replace` 和卸载。每实例最多 16 个未回收任务。只要还有任务未回收，即使子进程已经结束，`cfjit_swap` 和 `cfjit_close` 都返回 -6。先用 `cfjit_wait` 或 `cfjit_cancel` 逐一回收。[测试](tests/isolated/jobs.cf)覆盖容量、乱序收取、跨实例拒绝、过期句柄、快照状态和子进程回收。

`cfjit_wait` 从调用时开始计时。0 表示不限时，1 到 2147483647 表示毫秒。超时返回 -7 并回收直接子进程。参数错误和第一次读取时钟失败时任务仍在，可再次等待或用 `cfjit_cancel` 取消。整数任务要求结果指针，void 任务传空指针。插件退出和信号终止分别返回 -4 和 -5。私有写入不会带回父进程。

## 按名调用的两种执行模式

Linux 的 [`cfjit_run`](include/cfjit.h) 和命令行 [worker](src/worker.cf) 共用[入口生成和检查](src/named_call.cf)。选择普通模式可以执行可信的原生代码。沙盒模式检查生成的机器码，拒绝入口依赖的宿主导入，禁止访客读写标准流。两者都从所选入口追踪依赖，模块另有 `main` 时也不执行它。沙盒拒绝返回 -8，命令行状态为 18，均不降级。

`cfjit_run` 的 `out` 为空时要求 void。堆限额参数在普通模式下必须是 0。沙盒模式下 0 表示使用镜像上限，1 到 4096 MiB 只能收紧访客分配器的限额。[C 测试](tests/embed_modes.c)和[跨目标测试](tests/test_worker.cf)均验证了同一数组在 1 MiB 时触发陷阱、8 MiB 时返回 7。访客的堆限额不覆盖解码、编译和整个子进程的 RSS。

## 多线程宿主使用独立 worker

Linux POSIX 库提供 [`cfjit_run_i64v_worker` 与 `cfjit_run_void_worker`](posix/worker_client.cf)。传入同版可执行文件路径和 `.cflib` 字节，[启动层](posix/spawn.c)为每次请求创建匿名文件，再用 `posix_spawn` 运行新进程。内部协议使用子进程文件描述符 3，模块应保留该描述符。父进程只收取该 PID 的结果。超时从准备请求开始计算，写入和启动期间可能延后检查。超时返回 -7，库回收直接子进程。保持 `SIGCHLD` 可等待，避免其他线程代为回收。[四线程宿主](tests/embed_worker.c)检查异常退出、描述符计数和残留子进程。

多线程宿主可通过进程启动接口（如 `posix_spawn`）传入独立的参数数组，每个请求启动一次 `cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cflib ENTRY i64|void RESULT [ARG ...]`。宿主无需在本进程调用 fork 或获取裸地址。[worker](src/worker.cf) 在新的单线程 Linux 进程内通过子进程完成加载与调用。只接受单个本机模块，不能引用宿主回调、已加载模块或普通 CLI 的其他选项。

### 执行超时与回收（2026-12-13）

`--timeout-ms=N` 只能在模块路径前指定一次。N 必须是 1 至 2147483647 之间的无符号十进制整数，非法值返回 64。不指定超时时间，父进程会一直等待。计时从 fork 前读取 CLOCK_MONOTONIC 开始，覆盖子进程加载、验证、生成、链接和调用的时间，不含父进程读取模块和发布文件的时间。

父进程用 wait4 检查指定 PID 的退出状态。在支持 pidfd_open 和 ppoll 的系统上，父进程可以等待子进程退出事件。若无法使用该机制，就改用轮询，每次最多休眠 1 ms。到期时，如果已经观察到子进程退出，优先处理退出结果。否则父进程向该 PID 发送 SIGKILL，阻塞等待回收，丢弃回复并返回 124。调度和不可中断的 I/O 可能推迟返回。

在 `8b28ea9b` 归档副本 `target/coffee-seed/work/jit` 使用 `target/coffee-seed` 的 coffee2 和 tea，`-j 1`。定向验证最终 **2/2 通过**，两个文件在 x86-64 原生、QEMU AArch64 和 QEMU RV64 均通过。日志见副本 `coffee/jit/target/test/test_{worker,isolated}/run.log`。

- [worker 测试](tests/test_worker.cf) 用启动标记确认进入真实无限循环，检查 500 ms 计时、诊断、退出码和结果缺失。测试进程设为 Linux 子收割者，检查是否接收到存活或僵尸子进程。外层 GNU timeout 保留信号状态，防止把测试保护超时误判为 worker 返回 124。
- 覆盖空值、零、正负号、非数字、溢出、重复及错位选项，带超时的 panic、提前退出、信号、加载和签名失败，已有结果保护，以及超时后再次运行 void 和六参数整数入口。[隔离接口测试](tests/test_isolated.cf) 验证既有库调用。扩展至八参数后，两个测试均在 x86-64 原生、QEMU AArch64 和 QEMU RV64 通过，覆盖七、八参数的顺序、参数数量不符和上限检查。

### 早期 worker 验证

每次在私有目录中指定不同的未占用结果路径。只有 worker 正常退出且状态为 0 时才读取完整一行 `i64 <有符号十进制整数>\n` 或 `void\n`。插件输出保留在 stdout 和 stderr。结果文件在子进程正常返回后独占创建，已有文件不会被覆盖。路径冲突、写入失败或进程异常时丢弃结果。发布失败时插件可能已产生外部副作用。退出状态和调用示例见 [README](README.md#calling-an-export-from-a-multithreaded-host)。

在 `target/v6/jit-worker/tree` 的 `f41dfc7` 归档上覆盖当时的迁移和 JIT 改动，使用 `target/v6/run` 的工具和 `-j 1`。运行 `tea test --compiler "$(command -v coffee2)" -j 1 tests/test_worker.cf tests/test_isolated.cf`，**2/2 通过**。两个测试分别在 x86-64 原生、QEMU AArch64 和 QEMU RV64 通过。日志见 `target/v6/jit-worker/logs/test.log` 及副本中 `coffee/jit/target/test/test_{worker,isolated}/run.log`。

- [worker 测试](tests/test_worker.cf) 覆盖伪装成结果的插件 stdout、旧结果路径、i64 两端及越界、零与六参数、void、错误签名、缺失入口、损坏模块、panic、退出 0 和 42。
- 原生另验普通 main、缓存首次生成与命中、普通 sandbox 模式均返回预期的 42。插件信号 9 对应状态 15，结果目录不存在对应 73。并发启动两个独立 worker 分别取得 19 和 -23。争用同一路径时仅一个成功，另一个返回 73。未在实际多线程宿主内集成验证。

## 审计和改动

- 裸地址入口改名为 `cfjit_unsafe_sym`，不保留旧名别名。直接调用仍在宿主线程上运行，可能终止宿主。调用方负责核对 ABI，并在卸载或释放上下文前停止使用模块地址。
- [embed_core.cf](src/embed_core.cf) 只为代码区内可匹配 IR 定义的导出记录签名。逐项检查入口参数链，拒绝指针、浮点、窄整数、隐式错误参数和超限签名。调用时核对存活模块、符号名、地址、参数数量和返回表示。相同 IR 表示的源类型无法进一步区分。
- [isolated.cf](src/isolated.cf) 的 `cfjit_call_*` 调用已加载的函数，`cfjit_run_*` 将解码、生成、链接和调用都放在子进程里，且只允许本次新增的导出。两组都支持 `i64v_isolated` 和 `void_isolated`，分别返回整数结果或只报告调用状态。原一元 `i64_isolated` 接口复用整数向量路径。状态码见 [README](README.md#returning-plugin-failures-to-the-host)。
- [call_addr 降低逻辑](../ir/src/lower.cf) 最多传递 8 个整数参数。缺少地址或超过上限会在类型检查时被拒绝。向量接口接受 0 到 8 个连续的 i64，零参数可传空指针。负数、超限或缺少必要参数时在 fork 前返回 -1。签名不符返回 -2。void 入口正常返回时只写完成标记，不传回寄存器值。
- 父进程只等待本次 fork 的 PID，遇 EINTR 重试，最后解除回复页映射。子进程正常返回后才写入完成标记，因此 `exit(0)` 也会报告失败。子进程通过 `_exit` 结束，私有映射随进程释放。只有成功时才写结果。
- [cfjit.cfc](include/cfjit.cfc) 是 Coffee 接口声明，[cfjit.h](include/cfjit.h) 只补充 ABI 声明和说明。新增实现、测试与夹具均用 Coffee。入参在调用期间借用，不接管宿主缓冲区，无需迁移为 `take`。测试源码中没有写入 `self` 的方法。

## 本次定向验证

在 `target/v6/jit-api/tree` 使用 `git archive HEAD`（`f41dfc7`）加本次 JIT 改动。另在 `target/v6/jit-api/migrated` 使用包含同期 `&mut` 迁移的工作区快照。两份副本均用 `target/v5/seed-build` 的工具，将该目录置于 PATH 首位，在各自的 `coffee/jit` 运行 `tea test --compiler "$(command -v coffee2)" -j 1 tests/test_isolated.cf`。

- 两次各选中 1 个测试文件并通过。各自的 `target/test/test_isolated/run.log` 均记录 x86-64 原生、QEMU AArch64 和 QEMU RV64 宿主通过。
- [Coffee 宿主](tests/isolated/host.cf) 当时覆盖 0 到 6 个参数、顺序和有符号大整数、void 正常返回及提前退出、错误参数数量和类型、错误返回类型、空指针、同名导出冲突、替换后签名变化和卸载。原有 panic、信号、上下文存活及子进程回收检查继续执行。
- 用第一份副本的 PIC 对象链接动态库，`nm -D --defined-only` 确认新入口已导出、旧裸地址名已移除。日志在 `target/v6/jit-api/logs`。本次仅迁移既有 C 和 Python 示例中的符号引用，未运行这两种宿主或完整 JIT 套件。

## 历史验证（扩展签名前）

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

其他覆盖包括损坏的 IR 模块、错误签名、宿主注册别名、数据符号、无效参数、错误缓冲区边界、越界、退出 0 和 42、信号 9、负数和零返回、私有全局变量写入隔离，以及捕获 `NegativeInput` 后按应用约定返回 -27。后者的 API 调用状态为成功。

## 适用边界

- 同步 `*_isolated` 仅限单线程 Linux 宿主且没有超时。需要可读的 `/proc/self/exe`、可等待的子进程、适合 fork 后运行的回调。worker 还需要可读的 `/proc/self/cmdline`。超时只管理直接子进程。外部取消时应监督整个进程树，仅结束命令行 `--worker` 可能留下插件子进程。
- 普通进程隔离路径不降权。原生插件继承凭据、环境和打开的描述符，能按继承权限调用系统调用、读写结果目录、联网、发送信号或另起进程。私有目录与独占创建无法防止同权限插件伪造结果。运行不可信代码需由外部实施权限隔离、限制描述符和资源。
- 私有堆、全局变量和回调状态的更改不会写回宿主。继承的描述符、显式共享映射和外部副作用可能持续。进程隔离不提供共享内存调用语义。
- panic 文本留在 stderr。返回码 -4 和退出状态 1 无法区分 panic、越界和显式退出 1。应用的类型化错误需在插件入口内处理。
- ARM64 和 RV64 仅验证 Linux 用户态 QEMU，未验证真机和非 4 KiB 页。未注入 fork、mmap、wait4 失败或 EINTR，多线程 POSIX 库只在原生 Linux x86-64 验证。未测非 Linux 或跨进程资源耗尽。
