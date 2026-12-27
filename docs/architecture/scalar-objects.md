# Linux 实验目标的标量 ELF 对象

在[实验目标路线](targets.md#后续路线)的第一步中，三个架构都通过了 Coffee 调用 Coffee 的静态链接试验。使用 `--target=loongarch64-linux`、`--target=ppc64le-linux` 或 `--target=mips64el-linux` 时，加上 `--emit-obj` 即可生成小端 ELF64 `ET_REL` 对象。默认文件名为 `<输入路径>.o`。省略该选项时，驱动仍直接生成可执行文件。

调用方和库分别编译后，在 Linux 上可直接使用[内置标量链接器](../../coffee/ld/src/scalar_link.cf)。独立验收另用 LLD 链接相同对象。两种链接器各完成 12 次 QEMU 运行，全部退出 60。编译和内置链接均无需 LLVM。

## 如何分开编译

跨对象调用需要两份 Coffee 实现和一个只声明签名的 `.cfc` 文件。普通 Coffee 模块导入仍会展开到同一份编译输入中。

`calc.cfc`

```coffee
c def twice(x: int) -> int:
```

`calc.cf`

```coffee
c def twice(x: int) -> int:
    return x + x
```

`client.cf`

```coffee
from calc import twice of c

def main() -> int:
    return twice(21)
```

使用包含本改动的 `coffee2`，在上述文件所在的磁盘工作目录运行。最后一步预期退出 42。

```bash
coffee2 client.cf --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o client.o
coffee2 calc.cf   --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o calc.o
coffee2 --target=loongarch64-linux --link-objects client.o calc.o -o linked
timeout 10 qemu-loongarch64 ./linked
echo "$?"
```

## 产物约定

- [驱动分发](../../coffee/driver/src/main.cf)在标量路径单独写入并回读对象。对象的 `e_entry`、`e_phoff`、`e_phnum` 都是零，没有加载段。直接输出的 `ET_EXEC` 仍有固定入口 `0x400080` 和一个可执行加载段。
- [标量生成器](../../coffee/driver/src/scalar.cf)复用帧布局、参数搬运、返回地址保存和块内控制流。函数内分支就地回填。保留下来的直接调用，包括本文件内的调用，都先写入零目标的调用指令，再按指令在 `.text` 中的偏移写一条加数为零的 `RELA`。
- [对象写出](../../coffee/driver/src/scalar_object.cf)为每个输入生成一个 `.text`，以及 `.rela.text`、`.symtab`、`.strtab`、`.shstrtab` 和空的 `.note.GNU-stack`。已定义函数以降低后的名字写成全局强符号，带节内偏移和大小。外部引用按原名去重，写成 `SHN_UNDEF`。不同对象的辅助函数也需要避免重名。
- 有 `main` 的对象另定义 `_start`，它调用 `main`，再执行 Linux 退出系统调用。链接时只放入一份这样的对象。库可以没有 `main`，此时不生成入口桩。禁止自行定义 `_start`。

| 目标 | 机器号和标志 | 调用及重定位 | 已验收的范围 |
|---|---|---|---|
| LoongArch64 | 258，`0x43` | `bl`，`R_LARCH_B26`（66） | LP64D 标志，整数参数，经 PC 相对调用 |
| PPC64LE | 21，`2` | `bl` 后留 `nop`，`R_PPC64_REL24`（10） | ELFv2，本地入口偏移为零，双方都不使用 TOC |
| MIPS64EL | 8，`0x60000001` | `jal` 加延迟槽 `nop`，`R_MIPS_26`（4） | n64、非 PIC、软浮点标记，目标与 `PC+4` 同属一个 256 MiB 区域 |

MIPS64EL 的 `r_info` 先写小端 32 位符号号，再写 `ssym/type3/type2/type` 四字节。附加 `.MIPS.abiflags` 和含寄存器掩码的 `.MIPS.options`。对象生成时没有最终地址，调用范围由最终布局决定。未验收远调用、跨 TOC 或跨 MIPS 地址区域的跳板。

## 支持边界

- 对象中的所有函数要求 IR 参数和结果都是 `I64`。入口要求无参数且结果为 `I64`，沿用前端把无返回值的 `main` 降为返回零的规则。内部仍可做原标量子集的比较、字节运算、循环和分支。保留每函数 256 行及边参数临时槽上限。
- 外部调用只接受用户 `.cfc` 中固定参数个数的 64 位整数签名。发射时复核参数个数、实参和结果表示。拒绝窄整数接口、可变参数、内置库调用、`cf_syscall`、全局数据及原标量子集不支持的操作。ELF 只按名字解析符号，调用方声明和另一对象的定义必须一致，链接器不会核对 Coffee 类型。
- `--emit-obj` 不能与 `--static`、`--dynamic`、`--no-cc`、`--emit-flat`、`--emit-lib`、`--emit-lib=runtime`、`--incremental`、`--pic`、`--align`、调试或沙盒等选项组合。原直接执行路径仍拒绝跨对象调用。
- 验收限于这三个目标的 Coffee 标量对象。未验证第三方 C 对象、系统库、动态链接、Coffee 运行时、真机或自举。

## 如何判定通过

在 `PATH` 首位放入待测驱动所在的目录，在项目根目录运行以下两项。测试自身和它启动的编译命令都选用该驱动。

```bash
(cd coffee/driver && tea test --compiler "$(command -v coffee2)" -j 1 tests/test_scalar_objects.cf tests/test_scalar_targets.cf)
T="$PWD/coffee/driver/target/test"
cat "$T/test_scalar_objects/run.log"
cat "$T/test_scalar_targets/run.log"
```

[对象专项](../../coffee/driver/tests/test_scalar_objects.cf)在 `test_scalar_objects/scalar_objects/` 生成的用例比上面的最小示例覆盖更多。调用方两次引用 `scale`，通过别名调用十参数的 `combine`。第九个参数是 −9，第十个参数超过 32 位。库反向调用调用方的 `echo`，调用方复查宽返回值和跨调用保留的值。库内的 `wide` 在 `-O0` 下有调用重定位，`-O1` 可以内联它。

| 核对项 | 本次结果 |
|---|---|
| ELF 结构、符号、调用指令和重定位 | 15 个对象通过，含每目标 1 个无调用的叶函数对象 |
| 仅链接 `client.o` | 两种链接器各 6 次均因 `scale` 和 `combine` 未定义而失败，无输出文件 |
| 两个对象实链、QEMU 验证 | 3 目标 × 2 优化级别 × 2 输入顺序 × 2 链接器，24 次均退出 60 |
| 对象专项的驱动拒绝 | 45 次，均检查错误码、诊断和没有产物 |
| [直接执行回归](../../coffee/driver/tests/test_scalar_targets.cf) | 60 次运行、54 次拒绝通过，原单独拒绝对象的用例改为拒绝 `--emit-obj --static` |

默认布局先放 `client.o`。第二种布局反转输入顺序。LLD 还将 `.text` 放在 `0x12000000`，让 `_start` 位于库代码之后。两个布局运行相同的对象。缺少 LLD 或模拟器时专项打印 `SKIP`，须按日志扣除相应的链接和运行次数。本次没有跳过项。
