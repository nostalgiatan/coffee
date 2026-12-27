# IR 参考

`coffee/ir` 使用类型化 SSA，以块参数代替 phi。每个函数由一个 `Fun` 表示，函数信息按列存放在并列的整数数组中。设计动机见 [IR 的设计](../explanation/ir-design.md)。

## 指令的列

每条指令都有编号 `i`。用 `i` 作下标，可以从各列读出这条指令的信息。

| 列 | 含义 |
|---|---|
| `op` | 操作码(`Op`) |
| `rep` | 结果的表示(`Rp`) |
| `ty` | 附加的类型信息。`Alloc` 和 `Slot` 里是字节数。 |
| `a` `b` `c` | 操作数,具体含义由操作码决定 |
| `aux` | 附加整数:常量值、字段偏移、比较谓词、被调用函数号、边号 |
| `nx` `pv` | 同一个块里的下一条、上一条 |
| `uses` | 使用次数 |
| `ln` | 指令对应的展开后源码行号，未知时为 0 |
| `fwd` | 被替换成另一条指令时指向它 |
| `blk` | 所在的块 |

块有 `bfirst` `blast`(指令链)和 `pfirst` `plast` `npar`(块参数链)。边存在 `efrom` `eto` `eargs` `eargn` 里,边上传的参数放在 `pool`。

## 表示 `Rp`

标量:`Void` `I8` `I16` `I32` `I64` `F32` `F64` `Ptr`。聚合(切片、`buf<T>`、元组)是编号不小于 `rp_first_agg()` 的表示,按元素列表驻留。

## 操作码

| 组 | 操作 |
|---|---|
| 值 | `Param` `Const` `StrLit` `FnAddr` `Undef` |
| 整数运算 | `Add` `Sub` `Mul` `SMulHi` `UMulHi` `SDiv` `UDiv` `SRem` `URem` `And` `Or` `Xor` `Shl` `AShr` `LShr` `Neg` `Not` |
| 浮点运算 | `FAdd` `FSub` `FMul` `FDiv` `FRem` `FNeg` |
| 比较 | `Cmp`(整数,谓词 `Eq` `Ne` `SLt` `SLe` `SGt` `SGe` `ULt` `ULe` `UGt` `UGe`) `FCmp`(谓词 `OEq` `ONe` `OLt` `OLe` `OGt` `OGe`) |
| 转换 | `Trunc` `SExt` `ZExt` `FpToSi` `FpToUi` `SiToFp` `UiToFp` `FpExt` `FpTrunc` `Bitcast` `PtrToInt` `IntToPtr` |
| 聚合 | `Extract` `Insert` |
| 内存 | `Slot` `Load` `Store` `Field` `Index` |
| 调用 | `Call`(Coffee 函数) `CCall`(C 函数) `CallI`(间接) |
| 所有权 | `Alloc` `Free` `Drop` `Clone` `OwnMove` |
| 终结 | `Br` `CondBr` `Switch` `Ret` `Unreachable` |
| 向量循环 | `VLoop` 由 `vectorize` 产生，返回向量循环停下的位置，后续标量循环从这里继续。x86-64 实现见 [g_gen_vloop](../../coffee/ir/src/gen_x86_vec.cf)。 |

操作的性质(纯、可交换、读、写、终结、消耗、陷阱、分配)存在 `OpTab` 里。打印、验证、折叠都查这张表。

## 与所有权相关的操作

- `Alloc`:`ty` 是字节数,结果是 `Ptr`。
- `Free`:操作数 `a` 是指针。`aux` 是块大小加一,0 表示大小未知。后端可以忽略它。
- `Drop`、`Clone`:`aux` 是胶水函数号(`drop.N`、`clone.N`)。
- `Slot`:栈上的一块,`ty` 是字节数。可以出现在任何块里;后端把它们放进栈帧。

## 优化器

`opt.cf` 保留单函数优化的入口和执行顺序。各遍按职责拆分到 `opt_*.cf`:控制流与公共分析(`cfg`、`analysis`)、所有权(`own`)、公共子表达式与区间分析(`cse`、`range`)、循环与跳转优化(`licm`、`thread`、`strength`、`vector`、`invert`)、聚合值(`aggregate`)。共享开关在 `opt_flags.cf`。

| 遍 | 作用 |
|---|---|
| `fold_branches` | 条件恒定的 `CondBr` 变成 `Br` |
| `drop_unreachable` | 删除到不了的块 |
| `merge_blocks` | 只有一个前驱的块并入前驱 |
| `own_opt` | 若 `Alloc` 的唯一用途是同一块内后续的 `Free`，一起删除这两条指令。 |
| `move_last_clones` | 模块优化确认原值最后一次使用、同块释放、克隆与释放逻辑匹配且无可观察的钩子副作用时，用原值替换克隆并删除对应释放。 |
| `stack_alloc` | 在同一块内分配又释放,中间只有 `Load` `Store` `Field` `Index` 的 `Alloc` 改成 `Slot` |
| `escape_alloc` | 模块级逃逸分析:指针不逃出函数的 `Alloc`(可跨块释放、可传给不保留它的函数、可由只释放自己的 drop glue 释放)改成 `Slot`,`Free` 去掉 |
| `dead_code` | 无人使用的指令和块参数 |

`modopt.cf`(整个模块,被调用者先处理):内联、每个函数的效应摘要(读、写、分配、未知、不返回、可能不终止)、删掉结果无人使用且只读会终止的调用、由摘要推出的函数属性。

这些遍都作用在 IR 的列上。

## 验证器

[verify.cf](../../coffee/ir/src/verify.cf) 检查块的终结指令、边的参数个数和类型、操作类型及支配关系。`coffee2` 默认关闭该检查。加 `--verify` 后，在生成原生机器码前逐函数验证。`tea test` 编译测试程序时会传入此选项。要验证某一遍的结果，可在测试中直接调用 `verify(&f)`。

## 相关

- 阶段与目录:[编译流水线参考](pipeline.md)
