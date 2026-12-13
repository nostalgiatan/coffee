# Linux 实验目标的能力边界与验收

`loongarch64-linux`、`ppc64le-linux` 和 `mips64el-linux` 已能把单个
`def main() -> int` 中的整数计算、分支和循环直接编译为静态 ELF。
**三个目标均已通过 QEMU 用户态验收，合计 18 次运行、27 次预期拒绝。**
验收范围限于交叉编译出的标量程序，尚未验证真机或编译器自举。

## 按产物区分支持层次

| 编译目标 | 可用路径 | 边界 |
|---|---|---|
| Linux x86-64、AArch64、RV64 | 可重定位 ELF 对象、内置静态链接、运行时、JIT 和沙盒 | 内置动态链接仅支持 x86-64。宿主、种子和真机覆盖见[平台现状](../explanation/status.md) |
| [Windows x86-64](../reference/windows-backend.md) | Win64 调用约定、COFF 对象、MinGW-w64 链接 PE | 依赖外部链接器和 C 运行库，未接入 Coffee 静态运行时、JIT 或沙盒 |
| 本页三个 Linux 实验目标 | 共享前端和 SSA，各自编码机器指令，直接写出 ELF64 可执行文件 | 仅支持进程入口和退出，没有通用函数调用 ABI、对象和重定位、链接、运行时、JIT、沙盒或自举 |

三个实验目标使用相同的 SSA 子集。下表中的 ABI 标记用于生成 ELF 头，不能据此调用系统库。

| `--target=` 完整名称 | Coffee 编码器 | `e_machine` | `e_flags` | Linux `exit` 号 | QEMU 用户态命令 |
|---|---|---:|---|---:|---|
| `loongarch64-linux` | [emit_loongarch64.cf](../../coffee/ir/src/emit_loongarch64.cf) | 258 | `0x43`（LP64D，object ABI v1） | 93 | `qemu-loongarch64` |
| `ppc64le-linux` | [emit_ppc64le.cf](../../coffee/ir/src/emit_ppc64le.cf) | 21 | `2`（ELFv2） | 1 | `qemu-ppc64le` |
| `mips64el-linux` | [emit_mips64el.cf](../../coffee/ir/src/emit_mips64el.cf) | 8 | `0x60000001`（n64，noreorder） | 5058 | `qemu-mips64el` |

## 从 SSA 生成 ELF

三个目标共享同一条 SSA → ELF 路径。平台差异集中在指令编码、分支回填、退出系统调用和 ELF 头字段。

1. [驱动](../../coffee/driver/src/main.cf) 由 `scalar_machine` 识别完整目标名，关闭向量循环和循环强度削弱。模块展开、解析、局部类改名和调用特化沿用普通前端。`--emit-flat` 在这里写出源码并返回。
2. [scalar_program](../../coffee/driver/src/scalar.cf) 提升局部类，调用 [module_ast](../../coffee/ir/src/drive.cf) 做作用域、类型和所有权检查，降低为 SSA 并按优化级别处理。从模块中恢复的函数必须只有 `main`，入口无参数，返回 `I64`。即使省略 `--verify` 也会验证 IR。`--emit-ir` 可查看交给编码器的 SSA。
3. `ScalarCode.emit` 按逆后序遍历可达块。每个 SSA 行号对应一个 8 字节栈槽，常量直接装入寄存器。跳转前先把整条边的实参存入临时槽，再写回目标块形参，因而循环回边能安全交换两个值。固定栈帧为 2048 字节，函数行数 `f.ni ≤ 256`，每条边还须满足 `f.ni + f.eargn[e] ≤ 256`。
4. 三个编码器分别处理立即数、栈读写、整数运算、比较、分支及退出。共享层记录块地址并回填跳转，偏移越界时报错。MIPS 分支按 `PC + 4` 计算位移，延迟槽填 `nop`。`Ret` 直接用返回值发起 Linux `exit`。
5. `scalar_elf` 写出小端 ELF64 `ET_EXEC`，唯一的 `PT_LOAD` 段可读可执行，基址为 `0x400000`，入口为 `0x400080`。驱动调用 [write_executable](../../coffee/driver/src/static_link.cf) 写入、设置执行权限并回读校验。全程无需汇编器、`.o`、`cfld`、`cc` 或 `minrt`。

**判断能否编译要看降低和优化后留下的指令。** 操作数限于 `I64` 和 `I8`（含布尔条件）。

- 整数运算支持 64 位加、减、乘、取负、按位与、或、异或、左移、算术右移和逻辑右移。
- 控制流支持相等与不等比较、有符号和无符号大小比较、块参数、条件跳转、无条件跳转和返回。
- 仍需除法、取余、浮点、通用内存读写、分配或调用的程序会报错。源码里的 `syscall` 会降低成对 `cf_syscall` 的调用，也会被拒绝。

## 复现与验收

从仓库根目录运行。先按[自举说明](../../coffee/driver/README.md#bootstrap-on-linux)准备当前版本的 `coffee2` 和 `tea`。测试编译自身时使用 `--compiler`，编译样例时从 `PATH` 查找 `coffee2`。完整验收还需要上表三个模拟器和 `timeout`。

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

- **18/18 次运行通过**。3 个目标 × 3 个样例 × `-O0`、`-O1` 两档。每次先检查 ELF 类别、字节序、文件类型、机器号、标志和可加载段，并排除 `PT_INTERP` 与 `PT_DYNAMIC`，再限时 10 秒核对退出码。
- **27/27 次拒绝通过**。每个目标各测 5 个不兼容选项（`--emit-obj`、`--dynamic`、`--incremental cache`、`--emit-cir`、`--sandbox`）和 4 个程序（额外函数调用、带参入口、浮点比较、运行时调用）。每次先移除旧输出，要求编译器退出码为 1 或 2，且不生成输出文件。崩溃不算通过。
- **复验时检查 `run.log`**。缺少某个模拟器时，测试会打印 `SKIP`，仍检查 ELF 和拒绝用例。此时即使测试返回 0，也不能计入该目标的 6 次运行。

[宽整数专项](../../coffee/driver/tests/test_wide_literals.cf)额外覆盖高位非全一的 `u64` 字面量、移位、无符号比较、三变量轮换和溢出拒绝。包括 x86-64 对照在内共 64 项，[修复前后结果](validation.md)单独记录。

## 后续路线

1. **补齐标量回归**。为栈槽上限和分支位移补 Coffee 正反例。保留上述运行与拒绝矩阵，单列缺失模拟器的结果。
2. **逐平台接入对象与调用约定**。实现参数和返回值传递、寄存器保存、栈帧、符号及重定位。先用跨函数和跨对象调用验证每个平台的 ABI，再开放 `--emit-obj` 和静态链接。
3. **验证运行时和宿主能力**。补齐内存操作、系统调用和最小运行时后，扩大兼容性语料，分别验证 QEMU、真机和自举固定点。JIT、沙盒及发布包各自验收，独立记录支持状态。
