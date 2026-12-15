# 现状:缺什么、有什么问题、有哪些局限

编译器重构的独立实验、组合验证与待办统一见[架构路线与决策记录](../architecture/roadmap.md)。仅通过独立实验的数字不作主线性能承诺。

本页列出当前能力、限制和未验证项。实现结构见[总体架构](architecture.md)。第 6 节按日期保留历史验证记录，其中的实现和测试结果以当时版本为准。

## 当前主分支

- [入口函数独立编译](../architecture/modular-bootstrap.md#function-units)需要显式启用 `--function-units`。两版同时拆分时，[入口单改](../architecture/performance-paths.md#interface-edits)由 119.4 降到 101.9 毫秒。初次联合检查后可通过 [`--frozen-imports`](../architecture/modular-bootstrap.md#checked-imports) 固定依赖，离线修改入口。改动依赖仍需恢复源码并刷新记录。协程可在 `try` 和 `except` 中挂起，处理器首次等待必须为直接语句。原错误绑定只保留到首次等待。Linux 的 Tea 部署归档可用 `--pack` 和 `--unpack` 离线迁移，JIT 托管调用可在经过检查的无环依赖链上并发执行。
- [CFL2 资源绑定](../architecture/cflib.zh-CN.md)允许静态应用清理库中声明的整数句柄。[任务帧](../reference/async.zh-CN.md#挂起时保留库资源)可以保留直接或嵌套的库资源。尚不支持任意析构函数体和带资源绑定的 JIT 或共享库。工作区符号检索可以复用未打开文件的声明索引。[LSP 参数提示](../../coffee/lsp/README.zh-CN.md#参数提示)支持源码顶层函数与库函数。

- [模块化自举](../architecture/modular-bootstrap.md)已进入常规种子构建，`--modules-only` 可单独更新开发编译器。Linux x86-64、AArch64 和 RV64 都可仅凭同目标的库集合与清单重链接编译器。后两者在 QEMU 中验证。Linux ELF 已支持活跃字符串的等长增量回放。Windows 和 macOS 封闭程序支持模块生产、无源码链接和缓存镜像恢复，修改后仍需重新布局。
- [CFL2](../architecture/cflib.zh-CN.md) 支持带 `bool`、`u8`、`i32`、`u32` 字段的无环嵌套类和私有泛型函数的具名 `&int` 借用。Tea 可以[离线更新二进制依赖](../../coffee/tea/README.md#update-a-portable-library-offline)并核对可选摘要。LSP 可显示包含所有权的库签名，并复用未变化的磁盘引用结果，重命名仍会重新检查。Tea 可随 Linux 共享应用发布清单并用 `tea deploy --verify DIR` 离线核对。协程可持有包含多维定长数组和 `buf<[T; N]>` 的资源类，借用和切片仍不能任意跨挂起点。

- [条件编译](../../SYNTAX.zh-CN.md)支持按宿主、目标、特性、调试和测试模式选择分支。Tea 支持按目标系统选择依赖，LSP 跟随构建配置。Linux 有[四种构建预设](../reference/profiles.zh-CN.md)。
- Mac 可直接链接可写全局变量和 [33 个 libSystem 函数](../../coffee/ld/tests/mach-imports.md)，其他导入仍需 SDK。macOS 和 Windows ARM64 的托管 JIT 对象已接入并发调用和旧代回收。子进程入口仍要求单线程宿主，尚无沙盒。

- [模块化自举](../architecture/modular-bootstrap.md)允许从已联合检查的编译器库和清单直接重建程序。独立发布的[可移植库](../architecture/cflib.zh-CN.md)支持整数、布尔值、整数借用、只读长度、定长数组、字符串和无环嵌套类所有权转移，私有泛型在生产端特化。Linux x86-64、AArch64 和 RV64 的 Tea 支持混合静态和共享依赖，可用 [tea deploy](../reference/tea.zh-CN.md#部署-linux-共享应用) 将程序及其直接需要的共享库放入新目录。原生共享库输出支持自包含 Linux x86-64、AArch64、RV64 程序。Linux 线程库的 `cfjit_owner_replace` 可以让旧调用完成后再回收。跨库资源析构 ABI 尚未实现。
- [协程](../reference/async.zh-CN.md)支持嵌套控制流、等待 I/O、取消和自动关闭。构造器或工厂函数可直接返回多维定长数组，产生的资源可包含嵌套资源和带类型的缓冲区，并跨挂起点保存。`with` 支持这类资源，取消时也会清理。调度器单线程协作运行。父任务支持创建、等待和取消子任务组。
- [标准库](../../library/std/README.zh-CN.md)提供 HTTP 客户端和 WebSocket 服务端。Linux 的 [TLS 与 HTTPS](../../library/tls/README.zh-CN.md) 需独立链接 OpenSSL 3。
- [cflsp](../../coffee/lsp/README.zh-CN.md)支持 UTF-16 增量编辑、取消、引用和模块符号重命名。Linux、macOS 和 Windows 可按初始化时的目录列表扫描最多 64 个工作区根，共用文件预算。Windows 的 [tea recover](../reference/tea.zh-CN.md#tea-recover) 在中断后校验清单和锁，不能保证断电时的双文件原子性。
- [cfrules](../../apps/cfrules/README.zh-CN.md)在 Linux 回环地址提供可热更新的规则服务，仅加载可信 CFL2。

## 1. 平台和目标

| 项 | 现状 |
|---|---|
| Linux x86-64、aarch64、riscv64(含 rva22、rva23) | 编译器、链接器、JIT、沙盒都有。aarch64 和 riscv64 **只在 qemu-user 下测过**,没有在真机上跑过;riscv64 的向量扩展(RVV)在真硬件上的行为未验证 |
| [实验性 Linux 目标](../architecture/targets.md) | `loongarch64-linux`、`ppc64le-linux`、`mips64el-linux` 支持整数运算、分支、循环、模块内直接调用与递归。默认直接生成静态 `ET_EXEC`，`--emit-obj` 可生成[受限标量对象](../architecture/scalar-objects.md)（`ET_REL`）。内置 `--link-objects` 仅链接 Coffee 标量对象，未接入运行时、JIT 或沙盒，未验证真机与自举 |
| [Windows x86-64](../reference/windows-backend.md) | [原生预览](../../coffee/platform/windows/README.md)提供内置 PE 链接、Tea、LSP、独立 JIT、worker 和可信嵌入 DLL。Wine 下验证 COFF 自编译、Tea 离线打包、解包、锁定与测试、LSP 实例补全、[cfserver](../../apps/cfserver/README.md) 32 连接并发回环服务、[cfquery](../../apps/cfquery/README.md) 和 C、Coffee 宿主。MinGW-w64 可链接[预编译库](../../coffee/ir/tools/winembed/README.md)。[原生 Windows 自检](https://github.com/nostalgiatan/coffee/actions/runs/49186196182)已通过，无异常展开、静态运行时、增量构建或沙盒 |
| [可移植目标](../reference/portable-targets.zh-CN.md) | WebAssembly 支持局部字符串、缓冲区和整数宿主调用。macOS 与 Windows ARM64 可构建原生工具预览版，Windows ARM64 内置 PE 链接器。FreeBSD 和裸机需要宿主链接器。暂无 iOS 和 32 位原生目标 |
| 发布的包 | 只有 Linux:x86-64 原生,riscv64、riscv64-rva23、aarch64 由 x86-64 交叉编译。正式发布暂未包含 Windows 和 macOS。`v0.9.0` 的包在 `.gitattributes`、`editors/` 之前的提交上构建 |
| riscv64 的种子 | 没有。riscv64 的编译器能交叉编出并在 qemu 下自举到同样的字节,但从干净机器自举 riscv64 要先有别的机器上的编译器 |
| aarch64 种子 | 有,由 x86-64 交叉编出。在 qemu 下验证了自举不动点;CI 的 `seed-aarch64` 任务已在原生 AArch64 运行器完成自举和执行检查 |
| 编译器默认目标 | 读 `/proc/self/exe` 的 ELF 头判断运行所在的机器。没挂载 `/proc` 时判断失败,回落到 x86-64,在 aarch64 上会生成 x86 代码(此时要显式写 `--target=`) |

## 2. 链接和 C 互操作

- **三个实验目标的跨对象调用**已验证 Coffee 调用 Coffee。对象中所有函数的参数和返回值限于 `I64`，外部调用只接受用户 `.cfc` 中固定参数个数的 64 位整数签名。`--emit-obj` 写出对象后停止。验收时另用 LLD 静态链接，12 次 QEMU 运行均退出 60。编译器不依赖 LLVM。第三方 C 对象、系统库和动态链接均未验证。
- **Win64 入口**已用本轮自举编译器在 Wine 10.0 下通过两项专项。191 个兼容程序上轮在 Wine 运行，本轮核对 COFF 对象与上轮完全相同。`x86_64-linux-ms` 在 Linux 上用 ELF 验证调用约定。Windows 原生 CI 已验证 SDK 启动、非阻塞网络、目录联接拒绝和离线打包复建。结构化异常展开和调试器回溯未验证。
- **动态链接只有 x86-64。** aarch64、riscv64 的 `cfld` 只做静态链接;没有这两个目标的 C 库和加载器可测,所以没写。
- **动态链接不支持:** TLS 符号(`R_X86_64_GOTTPOFF`;C 里常见的 `errno` 经 `__errno_location()`,不受影响)、显式符号版本(按默认版本绑定)、懒绑定(全部 `BIND_NOW`,启动时解析所有导入)、PIE 和地址随机化(可执行文件固定装在 0x400000)、`-g` 的符号表(动态链接时不写)、生成共享库(`-shared`)。
- **静态链接 glibc 不行。** `cfld -lc` 对 glibc 的 `libc.a` 报未定义符号:它需要 IRELATIVE、TLS 和 glibc 自己的启动代码。`libm.a` 是链接脚本,读不了。要用 glibc 只能走动态链接或 `cc`。
- **没有 `cc` 时:** 静态路径只接受内置 C 库(`rt/src/min.cf` 提供的那一小部分,没有 `printf`)和以 `<库>.o`/`lib<库>.a` 放在 `.cfc` 旁的库。aarch64、riscv64 上依赖 glibc 其余部分的 C 库没有办法链接。
- **库的定位:** 静态对象必须是 `<库>.o` 或 `lib<库>.a`,放在 `.cfc` 所在目录或其 `lib/`。同时有 `.o` 和 `.so` 时自动模式选静态的。
- **`.cfc` 的限制:** 头文件转 `.cfc` 的生成器把头文件当文本读,不做预处理,不跟 `#include`,结构体变成不透明的 `object`;写不出的函数留成注释。按值传结构体给 C、C 返回结构体:没有系统的测试(测过的是整数、浮点、指针、回调和超过 8 个参数)。
- **回调:** 能把函数值传给 C。直接把具名函数当参数(`apply(inc3, 10)`)报 `unsupported: node kind 34`;内联写匿名函数当实参解析不了。要先 `let cb: def(int) -> int = def(x: int) -> int:` 并写好函数体 再传。
- **变长参数的 C 函数** 只在内置表里有 `printf` 一类的声明;自己的库里的变长函数没有专门测过。

## 3. 沙盒和 JIT

- **函数值靠 IR 改写实现**(`sbxfn.cf`):取函数地址变成编号,间接调用变成与同形状函数的比较链。代价:调用开销随这种形状的函数数线性增长;编号对不上时落到 `unreachable`(陷阱)。验证器本身仍然拒绝任何间接转移。
- **生成 Linux 运行时库时**，`cflib_emit.cf` 追加最小运行时，找出与其 `c def` 重名的用户顶层函数，给用户声明和直接调用的名字记号加 `__cf`。这也覆盖[插值中的调用](../../coffee/driver/tests/test_parse_reuse.cf)。匹配要求后接 `(` 且前面没有 `.`，因此不能覆盖所有函数值引用。
- **沙盒地址模式:** x86 仍保留 `gs` 模式,删除条件(基址模式不高于 `gs` 的两倍开销)没达到(2.09 倍),所以暂缓。
- **沙盒加载器不支持:** 超过 32 KB 的帧、栈上传参的调用(最多 8 个整数、8 个浮点参数)被拒绝。向量循环在 aarch64 的沙盒里不生成(标量循环做全部)。
- **riscv64 沙盒只有基础指令集的验证器**,rva22/rva23 的扩展指令在沙盒里没有对应的验证规则(向量循环在沙盒外使用)。
- [JIT 产品路线](../architecture/jit-ecosystem.md)记录并发和回收边界。Linux x86-64 的 [Rust 与 Python 绑定](../../coffee/jit/bindings/README.md)已通过集成测试。当前嵌入库最多同时保留 16 个上下文。Linux 的 `.a` 和 `.so` 可并发调用不同实例的可信导出，x86-64 已验证并发加载。同一实例支持无状态入口和显式可重入回调并发，状态访问或编译期间独占。独立 `cfjit.o` 由单个协调线程调用，可将纯整数批处理分给最多 16 个线程。单线程 Linux 父进程可使用同步 `*_isolated` 和最多 16 个未回收快照任务。多线程 Linux 宿主通过 `cfjit_run` 选择原生子进程或按名沙盒执行。后者验证机器码并拒绝访客标准流与宿主导入。实例忙或仍有任务时关闭返回 -6。模块的导入导出和名称随卸载释放。关闭时回收该实例的全部映射和记录，过期句柄和跨实例模块号都会被拒绝。详见[压力测试](../../coffee/jit/ISOLATION.md)。
- **JIT** 直接生成并在内存中链接机器码。Windows 支持可信进程内执行和带超时的命令行 worker。Linux 另有沙盒模式。

## 4. 优化和性能

- [2026-12-13 实测](performance.md)记录重构前的基线和集成测量。当时的全命中指对象复用，仍需展开和链接。现在[清单命中](../reference/pipeline.md#增量构建复用了什么)可以跳过展开和链接。清单未命中时能单独复用完整展开段的记号、模块声明位置、别名替换和部分长函数正文的解析结果。对象字节相同时也能沿用已验证的静态可执行文件，一个对象的存活代码变化时可尝试布局回放。校验仍需读取输入、对象和输出。动态链接和外部库链接不适用。
- [原生依赖](../../coffee/tea/NATIVE_DEPS.md)支持本地静态库的声明、排序和缓存校验。内置链接器对标记了 `.cf_gc1` 的对象按可达引用压实数据。普通对象、外部链接和动态库不使用这种压实。
- **语法树复用限于同一次编译**。嵌套类改名、JSON 调用改写和 IR 前端共用展开后的语法树。追加声明只解析新段。跨构建的 `.imports` 保存导入记号，[所有权摘要](../../coffee/driver/INCREMENTAL.md#跨文件返回借用)独立校验，借用来源变化会让传递调用方重新检查。
- **记号位置用 `u32` 存储**，单次词法输入长度必须小于 2³² − 1 字节。解析后保留字节源码和整棵语法树。IR 各表可复用空闲区间，表的高水位不能当作活跃数据量。[静态堆](../../coffee/rt/README.md)释放大块时归还系统，小块按 64 KiB 组回收，中等映射按档限量缓存。
- [私有对象优化](../../coffee/ir/OPT_OWNERSHIP.md)只在能排除地址外传和写入冲突时转发同块读取。未知调用、区间重叠或用户析构可能要求保留复制和存储。启用局部变量调试信息时保留相关写入。
- [整数矩阵乘四列融合](../../coffee/ir/OPT_JAM.md)只匹配 x86-64 和 AArch64 上特定的常量维度和步长，使用标量乘加。输出与输入重叠或有尾列时，相应部分走原循环。RV64 沿用原路径。
- 向量化器已有仿射下标、常数和运行时步长、可变步长的计数器,但:只在 rva23(RVV)、x86、aarch64 的一部分形状上启用;跨步访问在 aarch64、x86 上不向量化(`vec_wide` 只开在 rva23)。
- riscv64 相对 clang 的指令数(qemu 计数):最近一次测量 hash 1.14 倍、rva23 上 sieve 1.06 倍;其余基准没有逐个列在这里,溢出和常量重算还有残留。用 `ir/tools/rvbench/run.sh` 复测,不要信这里的数字。
- 沙盒基址模式比原生慢约 1.6 倍(解析器负载,主要是寄存器压力)。
- 增量构建支持跨单元内联小函数。`-j` 并行处理需要重编的单元，前端检查仍由父进程完成。没有链接时优化（LTO）。
- 没有 PGO。`cfprof` 是采样/计数工具,不回灌给编译器。

## 5. 语言和编译器

- **错误处理**支持 [`raises E`、`?`、`try/except` 和 `@catch`](../../SYNTAX.md#异常处理)。每个函数可声明一个 `Error` 或子类，按静态类型匹配最近的处理器。处理器不能覆盖该类型时会报 E113。入口函数和 C 导出函数不能声明传播。入口直接抛出未捕获的错误仍会退出进程。
- **接口与模块**支持[泛型函数的静态接口约束](../../SYNTAX.md#泛型)及[模块别名隔离](../../coffee/driver/MODULES.md)。只读接收者可由同名函数字段实现，调用时通过该字段动态分派。开放导入仍按词法展开，部分传递名称仍可能可见。
- **借用检查**能推导已知函数和方法的返回引用来源。普通资源参数只读，修改用 `mut`，转移用 `take`。`mut x: str` 可重绑调用者的字符串，不能直接修改字节。共享引用 `&T` 禁止写聚合字段或调用可变方法。能追踪类字段、元组、数组以及经 `object` 转回的局部引用。间接调用和复杂下标保守处理，指针算术、整数转换、外部存储和复杂别名仍可能丢失来源。详见[所有权规则](../../coffee/own/RULES.md)。
- **算术不陷阱:** 溢出回绕,除零不检查;越界下标会陷阱。
- **没有三目表达式、元组下标不支持。**
- **没有线程和原子操作** 的语言支持(运行时只有 `fork`/`waitpid`),我没有在树里找到对应的设计。
- **资源模型**中 `object` 只保存 C 句柄，需要包装类的析构方法管理寿命。切片 `b[i..j]` 不能存进 `let`，裸 `buf` 不能直接 `clone`。克隆类的缓冲区字段及 `buf_resize` 都会独立复制保留的资源元素，禁止复制持有析构资源的值。
- **第一代编译器**的 `--emit-ast`、`--jit`、C 依赖图生成器和部分运行时崩溃行为尚未移植。当前可通过 `tea jit` 或 `coffee2 --emit-lib=runtime` 配合 `cfjit` 运行程序。历史背景见 [stage0.md](stage0.md) 和 [compat](../../coffee/compat/README.md)。
- [标准库](../../library/std/README.md)的 `std.maps.StrMap` 写入时复制键和值，读取时返回独立字符串。`std.strings.split_lines` 和 `std.fs.read_lines` 返回独立的行。`read_lines` 先读完整个文件，内存需同时容纳原文和拆出的行。[LineReader](../../library/std/README.md#流式逐行读取)支持按字节限制单行长度和跳过超长行，调用方保留描述符。
- **诊断**按源映射显示文件、行、源码及列指示，常见错误附修复提示。无法映射时回退到展开文本。详见[驱动诊断](../../coffee/driver/DIAGNOSTICS.md)。

## 6. 构建、测试和发布

- [Tea 只支持本地依赖](../reference/tea.md#本地依赖与-tea-deps)。`tea deps` 按声明顺序深度优先列出 `[dependencies]`，共享包只列一次。`tea deps --test` 和测试还包含根项目的 `[test-dependencies]`。包名不隔离模块。源码依赖导出 `src` 搜索路径，原生依赖单独按链接顺序传递。[`tea std install`](../reference/tea-std-install.md)复制显式指定的本地标准库，拒绝覆盖。用 `tea init` 创建项目，[`tea lock`](../reference/tea.md#tea-lock) 固定声明的本地包和原生输入。支持[本地版本约束、离线归档和更新路径](../reference/tea.md#版本与离线更新)。尚无远端下载和版本求解。
- [`tea check` 和 `tea fmt`](../reference/tea.md#tea-check-与-tea-fmt) 分别提供无链接编译检查和基于词法记号的空白整理。检查仍会生成目标代码。格式化只处理明确指定的文件。测试发现、并发和运行时限由 Tea 直接处理。测试与 JIT 缓存共用 Linux 原生目录扫描。
- [`tea lsp`](../../coffee/lsp/README.md) 使用项目依赖和编译器前端，支持未保存文件、全文更新、诊断、顶层定义跳转和类型感知的实例补全。目前串行处理，按当前文档发布结果。
- `tea build` 和 `tea run` 在项目校验通过后调用驱动，默认使用[原生增量缓存](../../coffee/driver/INCREMENTAL.md)。`tea jit` 另用 `.cflib.inputs` 校验编译条件、源码候选和 CFL2。未引用文件的变化也可能触发重建，扫描失败则禁用复用。缓存与输出目录应位于可信的本地环境，同一时间只由一个构建进程写入。
- **远端运行状态未核实。** `cross`(安装 qemu-user、跑三个目标的门槛)和 `seed-aarch64`(`ubuntu-24.04-arm` 真机)是新写的,在 GitHub 上第一次运行之前未验证;本地只验证了它们调用的脚本。
- [验收记录](../architecture/validation.md)列出本地工具链、标准库、三目标自举及此前全包与 Wine 的分轮验证结果。`CIM3` 校验 JIT 工具、目标、验证设置、运行模式和 CFL2 内容。`tea prof --jit` 将映射保存在项目下并在采样后清理。
- **测试规模:** 各阶段 `tea test` 加 compat 的 63 个文件(1023 个用例),以及 [Coffee 跨目标检查器](../../coffee/ir/tools/cross_cases.md)的 191 个 `exits` 用例(在 riscv64、rva22、rva23、aarch64、两个沙盒上)。新增[固定种子的随机差分测试](../../coffee/driver/tools/differential.md)和资源缓冲区释放回归。尚未做覆盖率引导的模糊测试或全面的内存压力测试。
- **覆盖的缺口:** 兼容性测试在 aarch64 和 riscv64 上重点覆盖 `exits` 组，`rejected`、`balanced` 型在这两个目标上不适用或没跑。C 互操作在非 x86 目标上只有 `driver/tests/test_static_lib.cf` 一个测试。
- **种子是二进制。** 每次改编译器输出都要刷新,忘了刷新会让 CI 的"seed is current"失败。
- **工作流依赖:** 发布包的构建依赖 `qemu-user` 的 apt 安装;无法联网的环境构建不了跨目标包。

### 2026-12-13 基准与仓库清理

- 更新[架构说明](architecture.md)、各包 README、构建与测试指南，区分现行工具和历史记录。移除 42 个由测试写出的临时项目、日志、IR 和二进制文件，补充对应忽略规则。保留自举种子、生成器输入和编译器实际导入的生成源码。
- [运行基准](../../coffee/ir/bench/RESULTS.md)中的修改方法改用 `mut self`。11 个基准各两个版本的输出和退出码均符合预期。快速检查脚本也通过了 11 项。语料比对脚本要求新输出目录，x86-64 脚本用仓库内四个基准替代外部临时输入。已核对这四个程序的静态构建和三种 JIT 缓存生成，未重跑完整语料比对或 Callgrind。

### 2026-12-13 增量编译中的嵌套函数

修改调用方后，被缓存的大函数体会从语法树上断开，里面的匿名函数仍留在节点表中。此前所有权检查会读取这些函数未经类型检查的参数，使编译器提前退出。现在类型检查记录实际访问的函数，所有权摘要和诊断只遍历这些函数。

[增量回归](../../coffee/tea/tests/test_incremental.cf)先复现错误，修复后通过。编译器工程连续五次只改入口函数，每次重编 1 个单元、复用 108 个，运行结果含新文字。增量产物再次编译原始源码能复现完整构建的字节。类型和所有权各 8 个文件、两项带 ASan/LSan 的 IR 回归、两个工具测试和 108 个前端入口通过。最终两个种子已刷新，三个目标再次通过逐字节自举。

### 2026-12-13 Coffee 验证工具

- [C 名称表](../../coffee/sema/README.md)的 173 个函数和 1 个类型通过逐字节检查。[语料工具](../../coffee/driver/tools/corpus.md)可输出类型及所有权诊断。两个工具测试通过，混合路径的 108 个入口全部通过前端检查。移除依赖缺失 Rust 输入的差分脚本。
- [跨目标检查器](../../coffee/ir/tools/cross_cases.md)接入 CI。集成版在 QEMU 的四组静态目标和两组沙盒各通过 191 项，共 1146 项。此轮早于八参数扩展和模块去重修复。可选 Python 模拟器与后端实验工具仍保留。

### 2026-12-13 引用来源、数组和隔离调用

- [引用来源回归](../../coffee/own/tests/test_escape.cf)检查经聚合或 `object` 转回的局部引用。直接覆盖字段会替换旧来源，遇到分支、深层路径和下标会保守合并。
- [JSON 定长数组](../../coffee/driver/JSON_DECODE.md)按循环解码，取消 1024 项上限。长度与存储字节数须能用有符号 64 位整数表示。填满后移交缓冲区，长度不符报类型错误。4096 个整数、1025 个字符串、二维泛型资源及部分失败清理通过原生和 QEMU 验证，原生另通过 ASan 和 LSan。输入仍限 128 层，带自定义析构方法的类仍不能自动解码。
- [隔离调用](../../coffee/jit/ISOLATION.md)支持 0–8 个 i64 参数，返回 i64 或 void。`cfjit --worker --timeout-ms=N` 超时返回 124，只回收直接子进程，不限制插件权限。当时只有同步 `*_isolated`，要求单线程且无超时。七、八参数扩展后，两组隔离测试在 x86-64、QEMU AArch64 和 RV64 均通过。
- Linux x86-64 各轮累计通过 216 个包测试文件，含标准库 13 个。差分种子 `20261213` 覆盖 32 个程序、64 次原生执行、8 项诊断和 10000 组词法输入。以上为分轮测试，包含修正测试预期后的复验。
- [模块去重](../../coffee/driver/MODULES.md)修复相对入口和绝对 `-I` 混用时的重复加载。最终版复验三个模块测试、驱动、调试、动态与静态链接、增量构建。两个种子核对解压内容，x86-64 原生、QEMU AArch64 和 RV64 均逐字节自举。未做 ARM 或 RISC-V 真机验证。

### 2026-12-13 C 导入

- [C 函数](../../SYNTAX.md#导入-c-函数)统一写成 `from libc import write as output, strlen of c`。移除旧的 `use` 导入和关键字。库名必须是一段标识符，符号列表非空，支持逐项别名。只有实际的 `of c` 记号才会选择 C 声明，注释里的同名文本无效。
- 自动静态链接在模块解析时检查原始符号，避免重复扫描源码或把别名当成链接名。[模块测试](../../coffee/driver/tests/test_modules_from.cf)覆盖别名、制表符、注释、非法后缀、旧语法和运行输出。
- Linux x86-64 首轮 212/213 个测试文件通过，修正新增测试传参后复测通过。两轮自举逐字节相同。内部语法树标签改名后再次编译，产物仍相同。已刷新 x86-64 和 AArch64 种子。

### 2026-12-13 统一语法、借用和隔离调用

- [语法](../../SYNTAX.md)统一为 `T(field=value)`、空类 `T()`、`T.method()`、`elif`、`str` 和 [Coffee 模块导入](../../coffee/driver/MODULES.md)。仅 C 声明使用 `from … import … of c`。`let` 可以显式声明或遮蔽局部变量。自举过渡工具没有进入种子或源码。
- [共享借用回归](../../coffee/ir/tests/test_shared_access.cf)覆盖直接和间接写入、方法接收者和下标。[可变字符串](../../coffee/ir/MUT_STR.md)覆盖重绑、转发和旧值清理。显式写引用使用 `&mut T`。
- Linux [JIT](../../coffee/jit/ISOLATION.md) 当时允许按名隔离调用 0–6 个 i64 参数、返回 i64 或 void 的函数。进程内接口要求单线程，多线程宿主可启动 `cfjit --worker`。子进程不会回传私有写入，进程隔离本身没有权限限制或超时。底层 FFI 仍可用 `cfjit_unsafe_sym` 取裸地址。
- [JSON 解码](../../coffee/driver/JSON_DECODE.md)当时支持 `buf<T>`、长度为 1–1024 的定长数组和泛型类。每个递归环必须经过可为空的缓冲区。带析构器的类仍不支持，运行时容器深度上限为 128。
- Linux x86-64 首轮 206/213 个测试文件通过。修复标准库测试的导入根目录和直接 `raise IOError()` 的诊断后，最终编译器复测 24 个文件，含此前失败的 7 个，全部通过。随后将两组 JSON 模型接入常规测试，增加同一缓冲区重复可变借用的 E401 反例，定向复验这两个文件通过。各轮合计覆盖编译器和工具 200/200、标准库 13/13。Coffee 差分检查覆盖 32 个程序、64 次原生执行和 8 项诊断，词法随机输入 10000 组无差异。
- 两个压缩种子解压后分别与目标产物一致。x86-64 原生、AArch64 和 RISC-V 64 位 QEMU 的最终自举都逐字节一致。[模型测试](../../coffee/driver/tests/json_decode/models.cf)和[配置示例](../../library/std/examples/config.cf)在三个目标上通过，配置输出均为 `coffee:4096`，可变字符串转发示例均返回 4。未在 ARM 或 RISC-V 真机验证。
- 历史验证记录中的 `target/v1` 至 `target/v6` 为临时构建和测试目录。当前本地工具使用 `target/coffee-seed`，从仓库内的压缩种子即可重建。
- [Coffee 语料检查器](../../coffee/driver/tools/corpus.md)统一了四个前端阶段的入口。全前端检查通过 105 个入口。旧的 `*.cf.flat` 展开文件和 `a.out` 属于生成物，已从版本管理中移除。

### 2026-12-13 资源、错误处理与标准库集成

- [资源契约](../../coffee/ir/tests/test_resource_contract.cf)覆盖签名决定的借用和转移、`with` 和 `__drop__`。恢复错误或提前返回时会清理已取得的资源。`panic` 不做栈展开。[所有权优化](../../coffee/ir/OPT_OWNERSHIP.md)在能证明安全时消除复制和私有存储，调试模式保留局部变量的写入。
- [类型化错误](typed-errors-err5.md)支持子类与处理器链，循环报 E100。Linux 单线程宿主可用 [JIT 隔离调用](../../coffee/jit/ISOLATION.md)隔离插件退出，该阶段只支持 `(int) -> int`，后续已扩展。子进程的私有写入不会回传。直接调用裸地址仍可能终止宿主。
- [配置示例](../../library/std/examples/config.cf)使用 `File.open`、`Json.parse<Config>` 和 `@catch`。当时驱动只为[支持的普通类](../../coffee/driver/JSON_DECODE.md)生成解码函数，当时还不支持数组、递归类型和带析构的类。端到端测试覆盖读取成功、缺文件和字段类型错误。使用 `print` 的等价程序另经 AddressSanitizer 和泄漏检查，以上三种输入及畸形 JSON 共四种路径均通过。
- Linux x86-64 集成回归在迁移两个测试夹具并复验后，编译器及工具 195 个、标准库 12 个测试文件全部通过。Coffee 差分测试用种子 `20261212` 运行 32 个程序、64 次原生执行和 8 项诊断检查，词法随机测试 10000 次无差异。随后修复处理器链、增加解码限制和诊断提示，定向复验 IR 4 个、驱动 4 个、类型 1 个、compat 2 个文件，全部通过。
- 修复 `match` 绑定、`buf_resize` 和泛型实例化时复制析构资源的问题。六个独立反例（含同一泛型类的多层嵌套）均报 E104。最后定向复验 IR 6 个、类型 3 个、compat 7 个、驱动 1 个文件，全部通过。
- 刷新 x86-64、AArch64 种子并核对解压内容。最终版 x86-64 原生、AArch64 和 RISC-V 64 位 QEMU 自举均逐字节一致。两个模拟目标在集成回归版本运行配置样例均输出 `coffee:4096`，没有真机验证。

### 2026-12-12 第四至第八阶段集成

- 错误路径用独立的控制流分支清理已构造的值。新增[传播测试](../../coffee/ir/tests/test_propagation.cf)覆盖嵌套处理、重新抛出、赋值失败、循环、泛型、函数引用、方法和部分构造的对象。普通、增量、对象和 CFL2 模式都拒绝未处理的调用并定位 E113。
- [借用来源](../../coffee/own/tests/test_origins.cf)和[错误分支](../../coffee/own/tests/test_error_flow.cf)覆盖跨函数转发、引用越界、移动、可变别名与清理。循环比较格式化字符串暴露的 130 次临时值泄漏已修复，标准库回归通过。
- [接口测试](../../coffee/ir/tests/test_constraints.cf)检查按值、借用和嵌套泛型调用、方法签名与错误声明。模块测试覆盖同名导入、限定访问、遮蔽和依赖冲突。带约束的错误传播示例在 JIT 中返回 42，增量编译首次编译 1 个对象，第二次复用 1 个。
- [等值分支优化](../../coffee/ir/OPT_EDGE.md)在 `guarded` 对照样例中把原优化器生成的 9 条块内指令降到 4 条。这里只统计特定样例的指令，未测整体编译速度或运行加速比。
- x86-64 Linux 上用最终自举编译器和 `tea` 运行 12 个编译阶段，187 个文件全部通过。两个压缩种子解压后分别与对应架构的产物字节一致。原生 x86-64 和 QEMU 下的 AArch64、RISC-V 64 位自举均达到不动点。README 示例和接口、可变参数、所有权转移与错误传播的组合示例均在三个目标返回 42。没有在 ARM 或 RISC-V 真机上验收。
- [标准库](../../library/std/README.md)新增字符串、集合、整数转换、路径、参数和文件操作。文件读取直接返回 `str`，文件错误通过 `raises Error` 报告。最终标准库 8 个测试文件全部通过，连同编译器共 195 个。迁移的参数、文件和流测试另通过泄漏检查，标准输入输出重定向按字节核对通过。

- [原生差分](../../coffee/driver/tools/differential.md)与[词法差分](../../coffee/lexer/tools/README.md)都由 Coffee 实现。最终种子以 `20261212` 为随机种子，通过 32 个程序、64 次原生运行、8 个诊断检查和 10,000 组词法输入。参考计算独立编写，但也由 Coffee 编译，无法排除双方共有的编译错误。旧 Python 工具与新工具的同一随机种子生成不同用例。

### 2026-12-12 显式移动与可变参数

- [移动与借用](../../SYNTAX.md#移动操作转移所有权)使用 `take` 和 `mut`。原双变量移动、克隆语句及旧可变引用拼法已移除。前置 `mut` 参数只支持数值和布尔值。全局变量不参与可变借用，类的共享引用仍可能修改字段，跨函数别名分析仍有限制。
- x86-64 Linux 上 12 个阶段的 177 个测试文件全部通过，包含 1023 个 compat 用例、移动与可变实参的正反例、内存检查和 C 头文件往返调用。词法差分随机种子 `20261212`，1000 组无差异。
- x86-64 原生与 AArch64 QEMU 的自举结果分别和提交种子一致。README、语法参考的可变参数示例及移动和借用组合示例，在 x86-64 原生、AArch64 与 RISC-V QEMU 上分别用 `-O0`、`-O1` 执行，共 18 次均符合预期。
- [编译器差分](../../coffee/driver/tools/differential.md)使用种子 `20261212` 生成 32 个程序，其中 16 个使用 `mut` 和 `take`。默认优化和 `-O0` 共 64 次原生运行与 Python 参考结果一致，8 次诊断检查均通过。快速排序也通过了运行检查。
- [标准库](../../SYNTAX.md#包依赖)的 `IntBuf.push` 改用 `buf<int>` 和 `buf_resize`，修复扩容时从字段移出所有权导致的 E302。标准库在上述 177 个测试文件之外另有 2 个测试文件，覆盖扩容、克隆、转移和 `sys` 偏移读写。在 `library/std` 下运行 `tea test -j 2` 均通过，另用 Clang 链接 AddressSanitizer 运行，未报告泄漏。扩容测试还通过了 AArch64 和 RISC-V QEMU 验证。

### 2026-12-12 自动借用与所有权验证

- [自动借用](../../SYNTAX.md#字符串借用)适用于参数类型完全匹配的局部字符串、数值和布尔值。可变借用、类、缓冲区和返回引用的调用仍需显式借用。移动进容器后再次删除原变量会报 E300。
- 最终种子在 x86-64 Linux 上通过 12 个阶段共 175 个测试文件，按各文件最近一次测试结果统计。包含 1023 个 compat 用例，其中 5 个嵌套资源用例改为运行并检查泄漏。新增的借用测试覆盖了跨越 60 和 120 次借用后的冲突与正常访问。
- x86-64 原生和 AArch64 QEMU 自举均达到字节相同的不动点。字符串借用、标量借用和本地错误处理示例在 x86-64 原生、AArch64 QEMU 与 RISC-V QEMU 上的 9 次运行均符合预期。编译器差分 32 组、64 次运行和 2 个诊断检查通过。

### 2026-12-12 语法迁移验证

- 仓库源码、标准库、测试、工具和两个种子已改用[新语法](../../SYNTAX.md)。过渡编译器仅用于生成本地首个种子。当前编译器没有旧语法模式，compat 套件保留的是行为用例。
- x86-64 Linux 上运行 12 个阶段的 `tea test`，修正迁移中改变的测试输入后定向复测，合计 174 个文件通过。包含 1023 个 compat 用例和 23 个 `@catch` 用例。
- 随机种子 `20261212` 下，词法差分 1000 组无差异，编译器差分 32 组、64 次运行和 2 个诊断检查通过。x86-64 原生与 AArch64 QEMU 自举结果各自与提交的种子逐字节一致，未验证 AArch64 真机。

### 2026-12-12 内核稳定性验证

- x86-64 Linux:12 个阶段的 `tea test` 共 173 个测试文件通过,其中兼容套件 63 个文件、1023 个用例。IR 和兼容套件的泄漏检查在不受 ptrace 限制的环境中运行。
- `coffee/driver/tools/differential.py` 使用种子 20261212 生成 32 个程序,默认优化和 `-O0` 共 64 次执行与 Python 参考结果一致,另外两次未定义名字诊断符合预期。
- `coffee/ir/tests/test_resource_buf.cf` 的 5 个程序各以默认优化和 `-O0` 静态编译并在 x86-64、QEMU aarch64、QEMU riscv64 上运行,另在 x86-64 上运行普通 JIT 和两种沙盒模式,共 45 次退出值检查通过。
- x86-64 两代编译器逐字节相同。更新两个种子后核对了解压内容,aarch64 种子在 QEMU 下也能逐字节复现自身。未在 ARM 或 RISC-V 真机上验证,未运行完整的跨目标 CI。

## 7. 文档

- `docs/superpowers`、`docs/legacy-rust` 中的部分设计文稿是存档。当前实现见[总体架构](architecture.md)和[流水线参考](../reference/pipeline.md)，组合验证的范围与结论见[验收记录](../architecture/validation.md)。
- [英文文档](../README.md)是默认入口，另有[简体中文版](../README.zh-CN.md)。构建方式、编译器结构和测试依赖见[开发指南](../../DEVELOPMENT.md)。
