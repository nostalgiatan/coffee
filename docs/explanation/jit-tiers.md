# JIT 的分层、热替换和预处理

> 在 0.13 开发版的线程嵌入库中，`cfjit_owner_new` 创建托管实例。符合条件的标量模块按入口生成代码，首次调用、预绑定或导入只触发所需函数及其依赖。默认不预编译独立函数。宿主可用 `cfjit_owner_budget` 指定这一代允许后台预编译的累计上限。设为零后，正在处理的单元会完成，后台线程不再领取新任务。
>
> 如果纯函数组仍含本地调用，在 `-O1` 或 `-O2` 下累计 64 次受检调用后，可以申请以 `-O3` 重编译。升级只影响后续调用，正在执行的栈帧继续使用原映像。见[调度、生命周期与测量](../reference/managed-runtime.md)。
>
> 下文历史实验中的“一阶”和“二阶”指离线编译的两个版本。命令行执行 `main` 仍在运行前完成生成。历史测量保留当时的输入体积、计时边界和测试范围。

## 分层

`coffee2 -j 1 prog.cf --emit-lib=runtime -o prog.cflib` 生成 `prog.cflib`。`-O0` 写出未优化的 IR，`-O1` 在写出前完成模块优化。运行时模块在目标标志和构建标志中分别记录优化级别的低位和高位。生成器裁去未使用的 `min_rt` 辅助函数。`--emit-lib` 用于自包含的[可移植库](../architecture/cflib.md)。两种库共用 [CFL2 头和函数记录](jit-design.md#cfl2-模块)。

## 热替换

嵌入宿主以模块为单位[替换代码](../../coffee/jit/README.md#replacing-a-module)。模块内调用直接指向本模块的代码，跨模块调用通过导入槽绑定。`cfjit_replace` 保留旧映射。Linux、macOS 和 Windows 上的 `cfjit_swap` 在同一次操作中重绑定导入并回收旧映射，要求实例没有活动调用、修改操作和未回收任务。宿主还要提前停用相关裸地址。

托管实例不暴露可执行地址。托管替换会在发布前生成新模块并检查导入。发布后，新调用使用新版本，已经固定旧版本的调用可继续执行。最后一个这样的调用返回时，运行时回收旧映射。若发布时没有调用占用旧映射，可以立即回收。

## 实现路径

- **读写与生成**。`ir/tests/test_cflib.cf` 比较直接生成和 IR 往返后生成的目标文件。`ir/src/image.cf` 把代码、只读数据、可写数据和外部函数跳板放进映像，应用重定位。
- **加载器**。`cfjit prog.cflib` 读入模块，生成机器码并映射到内存，通过 `call_addr` 调用 `main`。早期静态二进制为 172 KB。`jit/tests/compare.sh` 当时对照原生执行，compat、lexer、parser、sema、types、own 共 90 个测试文件的退出码和输出全部一致。
- **沙盒 S1 到 S4**。见[沙盒的设计](sandbox-design.md)中的实现记录。
- **映像缓存**。[`tea jit`](../reference/tea.md) 默认带上 `cfjit --cache`，把映像存为 `.cflib` 旁边的 `.cim`。当前的 [CIM4 复用条件](jit-design.md#内存里的链接linux)包括工具和输入内容、目标、沙盒模式、IR 验证设置以及映像校验和。命中仍读取模块核对内容，跳过 IR 解码和机器码生成。沙盒每次运行都重新验证代码。

早期版本测得 4.4 MB 的 IR 模块（compat 的 `test_functions`）沙盒启动从 0.31 s 降到 0.12 s（含程序自己的运行），小程序本来就不到 10 ms，常驻内存从 768 KB 到 256 KB。

## 数据:分层值不值得做(2026-11-06)

当时用 `-O0` 和 `-O1` 分别生成一阶和二阶模块，`cfjit --time` 打印启动各段的毫秒数。基准是 `ir/bench` 的 11 个程序，每个取三次用户时间的最小值，另加编译器自身的 5.8 MB 模块。

以下数据比较一阶和二阶代码的运行速度。当时 `cfjit` 与原生构建生成的机器码相同，两者的耗时相差不超过 5%。

| 程序 | 一阶/二阶用时之比 |
|---|---|
| `acc`（小函数内联，常数取余） | 2.4 到 2.6 |
| `objects` | 1.36 |
| `matmul` | 1.3 到 1.4 |
| `collatz`、`sort`、`strings` | 1.05 到 1.2 |
| `fib`、`mandel`、`bits`、`sieve` | 1.0 到 1.04 |
| `hash` | 0.88（一阶更快，噪声以上） |

对最大的 5.8 MB 模块，`cfjit --time` 给出的累计时间分别为读文件 5 ms、IR 解码完成 57 ms、剪枝完成 69 ms、生成机器码完成 217 ms、映像完成 222 ms。同一模块的一阶版本只有 5.1 MB，但指令更多，生成机器码时累计耗时达 276 ms。命中映像缓存时，启动总耗时为 18 ms。沙盒模式下各阶段的时间相同。

**优化本身的代价**在前端。生成编译器自身的 IR 模块用时分别为 0.53 s（`-O0`）和 0.71 s（`-O1`）。`tea jit` 缓存模块，`cfjit` 启动时无需重复这一步。

当时的启动和执行数据支持以下判断。

1. `Gen` 的耗时随指令数增加。一阶版本指令更多，先用它启动、等代码变热再切换，没能缩短启动时间。能省下的只有优化器的 0.17 s，而当时优化器在 `cfjit` 之外运行。
2. 二阶比一阶快的幅度，多数程序在 1.0 到 1.4 倍，只有小函数密集的程序到 2.5 倍。这是 OSR 能追回的上限，而且只在程序已经在一阶里跑了很久之后才有用。
3. 最大的模块用 220 ms 就能全部生成代码，命中缓存只需 18 ms。对这组输入，直接使用二阶代码并缓存映像更简单，也更快。
4. 当时的数据不足以支持按热度自动重编译和栈上替换（OSR）。如果以后出现“模块大到生成要几秒”或者“同一个模块在多个未缓存的进程里启动”的场景，再回来看这一节。

## 生成速度:热点和改动(2026-11-06)

用 `valgrind --tool=callgrind` 以 `--no-run` 运行 `cfjit`（`--no-run` 生成完就退出，不运行程序。这台机器上 `perf` 没有权限）。被测的是编译器的 5.8 MB 模块，带符号构建（`-g --static`）。总指令数 44 亿，用时 222 ms。

| 热点 | 占比 | 原因 | 处理 |
|---|---|---|---|
| `verify`（IR 检查器）及其被调用者 | 约 35% | `Lower.put_fun` 对每个函数都跑。支配树的计算对每个块扫描所有块找前驱，平方级 | 先建前驱表(CSR)，检查器从约 70 ms 降到 7 ms，所以**默认保持开启**（`--no-verify` 可关） |
| `Lib.find` | 11% | `reach_from` 对每个调用做线性查找 | 先建名字号到函数的索引 |
| `read_file` 逐字节 `put_byte` | 14% | 每个字节一次追加和扩容检查 | 一次扩容，直接写 |
| `Obj.sym` | 6% | 符号表线性比较 | 开放寻址的哈希索引（编译器也受益） |
| `fnv64` | 2.5% | 没用缓存也算键 | 只在 `--cache` 时算 |
| `Gen.alloc_regs` | 14.6%（改后 20%） | 位集活跃分析：块数乘值数/32 个字，迭代到不动点 | 换成 SSA 路径探索：从每个“块内先使用”的值往前驱走到定义块，指令数 4.1 亿降到 1.5 亿。生成的代码与旧算法**逐字节相同**（编译器自己的构建、三个基准的目标文件都比过） |
| `Rd.var`、`Rd.byte`、`get_col` | 约 19% | 每个值一次调用 | `var` 加单字节快路径（效果在噪声里） |

结果：启动从 222 ms 降到 109 ms（读 IR 模块 43 ms，生成 60 ms，映像 4 ms），其中 IR 检查器开着，占 7 ms。编译器自己的编译（`--static` 构建）从约 0.71 s 到 0.66 s，因为 `Obj.sym` 和 `Txt.put_all` 的改动是共用的。当时读 IR 模块需要为每个值解码一次变长整数，约 430 万个值，是剩下最大的一块。

## IR 检查器要不要开,会不会影响安全

- **沙盒的隔离**不依赖它：隔离靠的是机器码验证器（`sbxcheck.cf`），不管 IR 对不对，生成的字节过不了验证器就不运行。
- **宿主进程的健壮性**。`read_cflib` 检查 `.cflib` 结构后，IR 仍可能有类型错误。保留 IR 检查可在机器码生成前拒绝这类输入。解码和编译期间的资源消耗需要在进程外限制。
- 因此现在默认开，并且在失败时拒绝运行（退出码 2）。当时让它开着的代价是 7 ms，是靠把平方级的支配树计算改成线性才换来的。
- 这次开启时发现了一个检查器的误报：`peek8(16)` 之类的运行时访存在 IR 里是 `load i8 <i64>`（地址是整数），检查器原来只认指针。已改成两者都认。编译器自己的流程一直忽略检查结果，所以这类误报没人看见。

把读取、检查和生成串成流水线，可以减少同时驻留内存的模块数据，但检查器仍要完成同样的计算。不同函数并行检查和生成有可能缩短耗时，这次实验没有测量并行生成。实际采用的办法是降低检查器自身的计算成本，保留默认检查。

## 第三阶:先看缺口在哪里

当时把六个基准手工改写成 C，分别用 `gcc -O2` 和 `clang -O2` 编译，比较它们与 Coffee `-O1`（当时的最高档）的用户时间。

| 程序 | 我们 | gcc -O2 | clang -O2 | 我们/gcc |
|---|---|---|---|---|
| `fib` | 0.13 | 0.03 | 0.06 | 4.2 |
| `mandel` | 0.19 | 0.10 | 0.10 | 1.9 |
| `matmul` | 0.19 | 0.13 | 0.13 | 1.45 |
| `collatz` | 0.15 | 0.09 | 0.08 | 1.6 |
| `sort` | 0.38 | 0.29 | 0.29 | 1.3 |
| `bits` | 0.39 | 0.40 | 0.38 | 1.0 |

差距在 1.3 到 2 倍（`fib` 例外，gcc 把一个递归调用变成循环）。看 `mandel` 的内循环反汇编，缺口不是需要剖析数据才能补的东西，而是普通的代码生成缺陷，对所有阶都有用：

1. **循环携带的值经过内存。**块参数的拷贝在“某个实参正是已写入的形参所在的寄存器”时走栈上的暂存区：每圈 3 次存加 3 次取。已改成寄存器间的并行移动（没有被后面的移动读取的寄存器先写，环用 rcx 或 xmm0 断开），`mandel` 从 0.19 降到 0.11，与 gcc 的 0.10 相当。
2. 常量（`2.0`、`4.0`）每圈重新用 `movabs` 加 `movq` 生成。没改。
3. 浮点比较后接分支生成的是 `ucomisd; seta; movzbl; ...; test; je`，不是 `ucomisd; jbe`。没改。

当时的反汇编已经能定位几处基础优化和代码生成问题。先修复这些问题，各层生成的代码都能受益。热块排布和热点内联依赖剖析数据，计划在上述问题修复后再衡量收益，决定是否值得引入运行时重编译。

## 长运行优化的机制

当时还考虑过一种方案。多数程序的一阶与二阶性能相近，能否只对运行时间足够长的程序再做一次优化？

当时的 `-O2`、`-O3` 和 `-O1` 是同一档，二阶代码在启动时 77 ms 就能全部生成。要让运行时重编译有收益，得先量出成本更高的优化能为热点节省多少时间。实验讨论过以下方向。

- 按运行时采样排布代码、决定内联（依赖剖析的优化，启动时没有数据，只能运行后做）。
- 更好的寄存器分配或循环优化，贵到不适合每个函数都做。
- 针对运行时才知道的值（循环次数、常量参数）特化，但静态类型的程序里这类机会少。

当时计划先实现第三阶优化，测出热点代码能节省多少时间，再决定是否引入代码替换机制。优化结果相同的情况下，单独切换代码不会带来收益。

## Float compare and branch

A float `<`, `<=`, `>`, `>=` whose only use is the branch right after it now sets the flags once
(`ucomisd`) and jumps on `ja`/`jbe`-style conditions; the `setcc`/`movzx`/`test` sequence is gone.
An unordered operand sets CF, so `a` and `ae` are false for NaN, as the compare requires. `==` and
`!=` still go through `setcc` pairs (they need the parity flag too). 

## Float constants in loops

A float constant used inside a loop is a value of its own for the register allocator, defined at the
entry of the function (when no edge leads back to the entry) and loaded there once with `movabs`+`movq`.
It takes one of xmm8 to xmm15 when it is not alive across a call; otherwise it is loaded at each use as
before. mandel now runs in 0.11 s against 0.10 s for gcc -O2. Test: `ir/tests/test_floathoist.cf`.

## Compile-time algorithms (profile of coffee2 compiling itself)

callgrind of `coffee2 driver/src/main.cf`, instructions: 11.02G before, 5.92G after (-46%), output unchanged.

| change | where | before |
|---|---|---|
| ownership liveness as bitsets per block; an event's answer from the variable's own events (binary search) instead of a variables x events table rewritten every round | `own/src/own.cf` `liveness`, `live_at` | 17% |
| forward ownership solve runs only blocks whose entry state changed | `own.cf` `solve` | 7% |
| `merge_blocks` takes edge counts once instead of scanning all edges per block | `ir/src/opt.cf` | 5% |
| value-number table is dropped, not cleared, when it was grown for a big function | `ir/src/fun.cf` `clear_vn` | 7% |
| keyword lookup by (start, length) pairs | `lexer/src/lexer.cf` | 5% |
| hashed lookups: `Names.find`, `Tys.intern`, `Lib.find` (lazy id index), members of a class or enum (`Syms.member_head`) | names.cf, ty.cf, lib.cf, sym_table.cf | about 15% together |

## Number formatting and a literal copy

`rt/fmt.cf` measured with 300000 f-strings of an int, a float and an int (`fm.cf`): 1.56G instructions
before, 1.23G after. The float path copied a 1.4 KB string literal on every call because
`let s = "literal"` allocates, copies and frees (malloc + memcpy + free) where indexing the literal
directly does not. `__cf_g_cached` now indexes the literal in place. The same copy happens for any
`let s = "..."` that is only read; a compiler change (bind it to the static text when `s` is never moved,
assigned or dropped early) is not done.

The limits of the float-constant hoisting were checked on a function with a non-inlined call before the
loop: the constants are loaded in every iteration there, as stated. Defining them at the loop's single
outside predecessor instead of the entry would fix it; not done.

In the original 6 MB compiler benchmark, cfjit took 48 ms to read the IR module, 67 ms to generate code and 119 ms in total.
