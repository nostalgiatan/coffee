# 第 8 阶段 · 在等值分支上折叠整数表达式

`guarded(x)` 只需比较一次。进入 `x == 7` 的真分支后，编译器就能确定 `x * 3 == 21` 成立，`x + 5` 等于 12。优化后的函数在条件成立时直接返回 12，否则返回原始的 `x`。

## 实现与安全边界

- [opt_cse.cf](src/opt_cse.cf) 复用 `cse_branches` 的支配树遍历。除入口块外，仅当块恰有一条可达入边，且该边是 `x == k` 的真边或 `x != k` 的假边时，才记录等值关系。常量可以在左侧。两条边即使来自同一块也计为两条。
- `facts` 以 SSA 值编号索引，`bound` 记录每块新建的绑定。进入子树时保留外层绑定，退出时只撤销本块新增的绑定。原始值的 `fwd` 保持不变。汇合块只继承支配它的条件，不合并来自不同入边的推测。额外空间为 O(指令数 + 块数)，无需重新计算支配树。
- 两个操作数均已知且为同宽整数时，用已有的 `fold2` 和 `cmp_fold` 计算加、减、乘、按位与、或、异或及整数比较，沿用整数回绕和有符号、无符号比较规则。通过 `replace_inst` 更新使用计数，原有 CFG 清理负责删除已确定的分支和不可达块。
- 不从 `undef`、指针、浮点比较或大小关系建立绑定。新规则不折叠除法、取余、移位、调用或内存访问，不向块参数推导新常量。新生成的常量直接取值，避免以新增编号访问按原指令数分配的表。

## 定向验证

2026-12-12，在 `target/parallel/opt/pinned` 中取 `e87b5f5` 的依赖和同一份 [test_opt_edge.cf](tests/test_opt_edge.cf)，仅替换 `opt_cse.cf` 做对照。使用已有 `target/v3/coffee2 -j 1 --verify` 编译测试，测试内部调用当前源码的优化器。原实现触发 10 条断言失败，更新版退出 0。日志为 `pinned/baseline.log` 和 `pinned/updated.log`。

| 样例和计数口径 | 未优化 | 原优化器 | 本次优化器 |
| --- | ---: | ---: | ---: |
| Coffee 源码 `guarded` 的块内指令 | 14 | 9 | 4 |
| 手工 IR `wrapped` 的块内指令 | 9 | 9 | 5 |
| `wrapped` 的基本块 | 5 | 5 | 3 |
| `wrapped` 的条件分支 | 2 | 2 | 1 |

计数包含终结指令，不含块参数和块外常量。手工 IR 在优化前后均调用 `verify`。测试覆盖 i8 回绕后按无符号比较、i16 位运算链、常量在左侧的 `Ne`、嵌套条件和两个变量相乘。反例检查另一侧的动态值、汇合点、同目标双边、循环回边、外部调用和除零指令。除零用例只检查 IR 结构。

共享工作区的 `test_opt_edge.cf` 与 `test_cflib.cf` 最后一次定向运行通过 2/2。并行编辑期间 `own.cf` 和 `diag_source.cf` 曾导致编译失败，依赖更新后复测通过。

复现时先记下仓库根目录的绝对路径，工作目录及 `TMPDIR`、`TMP`、`TEMP` 均设为仓库下的 `target/parallel/opt`。用 `target/v3/tea test -j 1 --compiler <仓库>/target/v3/coffee2` 指定这两个测试的绝对路径，按 [coffee.toml](coffee.toml) 的顺序用 `-I` 逐项传入绝对目录。测试日志在工作目录的 `target/test/<测试名>/`。

这些数据只衡量样例 IR 和本机行为。未测运行时间、编译开销、其他架构或全量回归，未构建编译器或刷新种子。

## 本机执行检查

下面的 Coffee 程序复用仓库内的 `drive` 和 `ld/src/exe`，在 x86-64 Linux 上逐项检查 0 至 255。O0、O1 均返回预期值 73，见 `native.log`。将代码块保存为上述工作目录的 `check_guarded.cf`，用同一 `coffee2 -j 1 --verify` 和上述包含目录，另加 `-I <仓库>/coffee/driver/src` 与 `-o check_guarded`，在该目录运行生成的程序。此项单独执行，常规 IR 测试仍使用原有包配置。

```coffee
from drive import *
from exe import *
from libc import chmod of c

def run_guarded(level: int, path: &str) -> int:
    let src = "def guarded(x: int) -> int:\n    if x == 7:\n        if x * 3 == 21:\n            return x + 5\n        return 99\n    return x\n\ndef main() -> int:\n    for i in 0..256:\n        let want = i\n        if i == 7:\n            want = 12\n        if guarded(i) != want:\n            return 1\n    return 73\n"
    let obj = build_src(src, level)
    if obj.n == 0:
        return -1
    let l = new_linker()
    l.add_file(&obj, &txt_of("guarded.o"))
    let exe = link_exe(&l)
    if exe.n == 0:
        return -2
    let name = txt_of(path)
    write_file(&name, &exe)
    if not read_file(&name).same(&exe) or chmod(path, 493) != 0:
        return -3
    let status = system(path)
    if status < 0 or status % 256 != 0:
        return -4
    return status // 256

def main() -> int:
    let raw = run_guarded(0, "./guarded_raw")
    let opt = run_guarded(1, "./guarded_opt")
    say(f"guarded(0..256): O0={raw}, O1={opt}, expected 73 each\n")
    if raw != 73 or opt != 73:
        return 1
    return 0
```
