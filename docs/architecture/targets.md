# Linux 实验目标的能力边界与验收

`loongarch64-linux`、`ppc64le-linux` 和 `mips64el-linux` 默认直接生成静态 ELF64 可执行文件，支持模块内标量调用、自递归和互递归。加 `--emit-obj` 可分别编译调用方和库，生成[可重定位标量对象](scalar-objects.md)。

直接生成的程序通过了 60 次 QEMU 运行测试，另有 54 次编译按预期被拒绝。跨对象测试只覆盖 Coffee 调用 Coffee。内置链接器和 LLD 各完成 12 次链接与运行，程序退出码均为 60。使用 `--link-objects` 时无需外部链接器。

## 按产物区分支持层次

| 编译目标 | 可用路径 | 边界 |
|---|---|---|
| Linux x86-64、AArch64、RV64 | 可重定位 ELF 对象、内置静态链接、运行时、JIT 和沙盒 | 内置动态链接从 x86-64 扩展到了其余两个架构。宿主、种子和真机覆盖见[平台现状](../explanation/status.md) |
| [Windows x86-64](../reference/windows-backend.md) | COFF、PE、面向 Windows 的 `.cflib` 运行时库、[编译器、Tea、LSP 与可信 JIT](../../coffee/platform/windows/README.md)、[预编译库](../../coffee/ir/tools/winembed/README.md) | 早期 Wine 验收的工具包用 MinGW-w64 构建，内置链接限单个 Coffee 对象，宿主没有增量构建、Coffee 静态运行时或沙盒。后续内置 PE 链接已支持多对象输入，原生 Windows 也已纳入验证 |
| [可移植目标](../reference/portable-targets.zh-CN.md) | 独立整数 Wasm 模块，macOS、Windows ARM64、FreeBSD 及无操作系统目标的对象 | 原生对象需要宿主链接器 |
| 本页三个 Linux 实验目标 | 直接写出 `ET_EXEC`，或用 `--emit-obj` 写出带调用重定位的 `ET_REL` | 仅对象路径接受受限的外部函数声明。内置链接仅接受 Coffee 标量对象，未接入运行时、JIT 或沙盒，未验证真机和自举 |

三个实验目标使用相同的 SSA 子集。下表中的 ABI 标记用于生成 ELF 头，不能据此调用系统库。

| `--target=` 完整名称 | Coffee 编码器 | `e_machine` | `e_flags` | Linux `exit` 号 | QEMU 用户态命令 |
|---|---|---:|---|---:|---|
| `loongarch64-linux` | [emit_loongarch64.cf](../../coffee/ir/src/emit_loongarch64.cf) | 258 | `0x43`（LP64D，object ABI v1） | 93 | `qemu-loongarch64` |
| `ppc64le-linux` | [emit_ppc64le.cf](../../coffee/ir/src/emit_ppc64le.cf) | 21 | `2`（ELFv2） | 1 | `qemu-ppc64le` |
| `mips64el-linux` | [emit_mips64el.cf](../../coffee/ir/src/emit_mips64el.cf) | 8 | `0x60000001`（n64，noreorder） | 5058 | `qemu-mips64el` |

## 从 SSA 生成 ELF

三个目标共享同一条 SSA → ELF 路径。平台差异集中在指令编码、分支回填、退出系统调用、调用重定位和 ELF 元数据。

1. [驱动](../../coffee/driver/src/main.cf) 由 `scalar_machine` 识别完整目标名，关闭向量循环和循环强度削弱。模块展开、解析、局部类改名和调用特化沿用普通前端。`--emit-flat` 在这里写出源码并返回。
2. [scalar_program](../../coffee/driver/src/scalar.cf) 调用 [module_ast](../../coffee/ir/src/drive.cf) 检查、降低和优化模块。直接生成可执行文件时必须有 `main`，库对象可省略。若有 `main`，要求入口 IR 无参数且返回 `I64`。前端会把无返回值的 `main` 降为返回 0。逐个验证所有保留函数，包括未调用的函数。`--emit-ir` 可查看各函数的 SSA。
3. 有 `main` 时，入口桩调用它并用返回值执行 Linux `exit`。`ScalarCode` 按逆后序发射每个函数的可达块，按函数回填块间跳转。生成直接调用时检查参数个数、实参和返回值的表示。
4. 每次调用分配独立的 16 字节对齐栈帧，按需预留传出参数区、每行 8 字节的 SSA 槽和并行复制块参数的临时槽。常量直接装入寄存器。每函数 `f.ni ≤ 256`，每条可达边 `f.ni + f.eargn[e] ≤ 256`。调用前先写栈参数再装寄存器，进入函数后先保存寄存器参数再读取栈参数。递归深度受进程栈限制。
5. **直接生成可执行文件**时，驱动在全部函数定位后回填模块内调用，越界即报错。`scalar_elf` 写出小端 ELF64 `ET_EXEC`，唯一的 `PT_LOAD` 段可读可执行，基址为 `0x400000`，入口为 `0x400080`。驱动调用 [write_executable](../../coffee/driver/src/static_link.cf) 写入、设置执行权限并回读校验。全程无需汇编器、`.o`、`cfld`、`cc` 或 `minrt`。
6. **指定 `--emit-obj`** 时，[对象写出器](../../coffee/driver/src/scalar_object.cf)生成小端 ELF64 `ET_REL`，没有加载段或入口地址。每个保留的直接调用在 `.rela.text` 中有一项重定位，包括同一对象内的调用和 `_start` 对 `main` 的调用。LoongArch64 使用 `R_LARCH_B26`，PPC64LE 使用 `R_PPC64_REL24`，MIPS64EL 使用 `R_MIPS_26`。最终调用距离取决于链接布局。

## 标量调用约定

两种产物共用帧布局。前八个参数走整数寄存器，后续参数从表中所列的调用者栈偏移起，每个占 8 字节。活跃值保存在本帧中，跨调用无需依赖易失寄存器。

| 目标 ABI | 前八个参数 | 返回值 | 第 9 个参数 | 调用与返回 |
|---|---|---|---|---|
| LoongArch LP64D | `a0..a7` | `a0` | `sp+0` | `bl` / `jirl`，本帧保存 `ra`，大偏移借用 `t0` |
| PPC64 ELFv2 | `r3..r10` | `r3` | `r1+96` | 本地入口 `bl` / `blr`，`stdu` 建栈链。调用者留 32 字节链接区，LR 存在其 `r1+16`。有栈参数时另留八个寄存器参数的位置 |
| MIPS n64 | `$4..$11` | `$2` | `sp+0` | 非 PIC `jal` / `jr ra`，本帧保存 `ra`。目标须与 `PC+4` 同属一个 256 MiB 区域。分支按 `PC+4` 计算位移，延迟槽填 `nop` |

**判断能否编译要看降低和优化后留下的指令。** 直接生成可执行文件时，参数和结果限于 `I64`、`I8`（含布尔值），辅助函数也可返回 `void`。对象中所有函数的参数和返回值都必须是 `I64`。两种路径都按 Coffee IR 的有符号形式保存字节值，函数内部可做字节位逻辑、截断和扩展到 64 位。

- 整数运算支持 64 位加、减、乘、取负、按位与、或、异或、左移、算术右移和逻辑右移。
- 控制流支持相等与不等比较、有符号和无符号大小比较、块参数、条件跳转、无条件跳转和返回。
- 仍需除法、取余、浮点、通用内存读写、分配或间接调用的程序会报错。两条路径都拒绝 `syscall` 降低产生的 `cf_syscall` 调用。

## 跨对象调用

普通 Coffee 导入仍展开到同一模块。直接生成可执行文件时，所有被调用的函数都须在模块内定义。分开编译时，调用方用 `from calc import twice of c` 引用用户 `calc.cfc` 中的 `c def` 声明。只接受固定参数个数、参数和结果全为 64 位整数的外部函数，不支持内置库调用、可变参数或全局数据。

对象至少要定义一个函数。定义均为全局强符号，辅助函数也应避免跨对象重名。外部引用按原名去重，记为 `SHN_UNDEF`。链接器只按符号名解析，声明与定义的类型须由双方保证一致。只有定义了 `main` 的对象才生成入口桩 `_start`。链接时只放入一个这样的对象，禁止自行定义 `_start`。

## 复现与验收

[跨对象专项](scalar-objects.md#如何判定通过)单独检查了 15 个对象、45 次驱动拒绝，以及 两种链接器各 6 次缺少库对象时的链接失败。每个目标分别用 `-O0` 和 `-O1` 编译调用方和库，再由 Coffee 和 LLD 按两种输入顺序独立链接。缺少 LLD 或 QEMU 时，日志中的 `SKIP` 项不计为通过。第三方 C 对象、系统库、动态链接和远调用跳板均未验收。

以下只复验**直接执行路径**。从仓库根目录运行。先按[自举说明](../../coffee/driver/README.md#bootstrap-on-linux)准备当前版本的 `coffee2` 和 `tea`。测试编译自身时使用 `--compiler`，编译样例时从 `PATH` 查找 `coffee2`。完整验收还需要上表三个模拟器和 `timeout`。

```bash
W="$PWD/target/coffee-seed"
D="$PWD/target/scalar-check"
mkdir -p "$D"
export TMPDIR="$D" TMP="$D" TEMP="$D" PATH="$W:$PATH"
(cd coffee/driver && tea test --compiler "$W/coffee2" -j 1 tests/test_scalar_targets.cf)
T="$PWD/coffee/driver/target/test/test_scalar_targets"
cat "$T/run.log"
```

[test_scalar_targets.cf](../../coffee/driver/tests/test_scalar_targets.cf) 会在 `$T/scalar_targets/` 生成样例。可在同一终端单独检查 `swap`，以下每个 QEMU 命令的预期退出码都是 **73**，可紧接着用 `echo "$?"` 查看。

```bash
src="$T/scalar_targets/swap.cf"
coffee2 "$src" --target=loongarch64-linux -O1 --static --verify -j 1 -o "$D/la"
coffee2 "$src" --target=ppc64le-linux    -O1 --static --verify -j 1 -o "$D/pp"
coffee2 "$src" --target=mips64el-linux   -O1 --static --verify -j 1 -o "$D/mi"
qemu-loongarch64 "$D/la"
qemu-ppc64le "$D/pp"
qemu-mips64el "$D/mi"
```

| 样例 | 检查点 | 预期退出码 |
|---|---|---:|
| `wide` | 循环计算 65537²，识别 32 位截断，检查负数和有符号比较 | 42 |
| `loop` | 奇偶分支、按位运算、循环累加 | 36 |
| `swap` | 回边并行传参，交换三次，附加 `--static --verify` | 73 |
| `call`、`mixed` | 普通调用、寄存器与栈参数、保存返回地址 | 42、59 |
| `fib`、`mutual` | 自递归、多层调用、互递归 | 55、71 |
| `bytes`、`rotate` | 布尔和字节、10 参数递归轮换 | 83、74 |
| `large`、`repeat` | 160 个参数和连续 30 万次调用，仅 `-O0` | 161、43 |

- **60/60 次运行通过**。每个目标各有 9 个样例跑 `-O0`、`-O1` 两档，另有 2 个样例只跑 `-O0`。核对 ELF 头和可加载段，排除 `PT_INTERP` 与 `PT_DYNAMIC`，限时运行并检查退出码。
- **54/54 次拒绝通过**。每个目标各测 5 种不兼容的选项组合（含 `--emit-obj --static`）和 13 个越界或不支持的程序。检查错误诊断、正常错误退出和没有生成产物。[编码器测试](../../coffee/ir/tests/test_scalar_branches.cf)另查分支与调用位移、对齐和 MIPS 延迟槽。
- **复验时检查 `run.log`**。缺少模拟器时会打印 `SKIP`，不能计入该目标的 20 次运行。

[宽整数专项](../../coffee/driver/tests/test_wide_literals.cf)额外覆盖高位非全一的 `u64` 字面量、移位、无符号比较、三变量轮换和溢出拒绝。包括 x86-64 对照在内共 64 项，[修复前后结果](validation.md)单独记录。

## 后续路线

1. **扩大链接验证范围**。内置链接器已支持三个目标的调用重定位。下一步检查大型代码布局和远调用边界。
2. **验证运行时和宿主能力**。补齐内存操作、系统调用和最小运行时后，扩大兼容性语料，分别验证 QEMU、真机和自举固定点。JIT、沙盒及发布包各自验收，独立记录支持状态。
