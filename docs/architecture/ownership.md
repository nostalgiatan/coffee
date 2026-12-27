# 从 Flow 到 Lower：谁还负责析构

[目录](README.md) · [源码追踪](baseline.md) · [目标数据流](dataflow.md) · [函数体的生命周期](short-ast.md)

在 `dc27ead` 中，前端只从 Flow 取得诊断。现在 [prepare_ast](../../coffee/ir/src/drive.cf#L206) 还会保留直接取址位置的索引，供 Lower 复用。两个阶段需要不同的控制流图（CFG）。Lower 仍要识别所有权转移，并用 SSA 标志记录局部变量在各条路径上的持有状态。

## 资源替换与借用来源

[连续克隆嵌套字段](../../coffee/own/tests/test_clone_chain.cf)时保留各字段指向的原借用来源。后续修改源对象不会改变已有副本中的借用。[嵌套字面量和成员赋值](../../coffee/own/tests/test_clone_store.cf)只沿克隆路径剩余的字段后缀传播，无法证明父来源时保留冲突诊断。[协程恢复后重新赋值](../../library/std/tests/test_async_reassign.cf)要求同一语句块、返回同一类且未被遮蔽的直接构造器或工厂以及前后两次直接等待。也支持无挂起点、带最终 `else` 的[完整分支](../../library/std/tests/test_async_owner_choice.cf)。旧值在赋值后释放，新值在下一次等待时转入帧，取消路径只析构仍然拥有的值。

## 跨库和跨挂起点的清理

[可移植资源类](../../coffee/ir/tests/portable-drop-plan.md)使用现有的 `__drop__`，可将一个直接声明的 `int` 字段交给应用释放。未返回的所有者按形参逆序清理。每个对象先执行绑定，再按声明顺序清理子字段，最后释放自身。返回已有所有者时不在库内清理它。调用方使用同一份字段布局和绑定，缺失实现或签名不符时报 E115。

[嵌套借用](../../coffee/own/tests/test_nested_reborrow.cf)按完整成员路径跟踪可修改字符串来源。改写字段或其父对象后应使用新来源，兄弟字段保持独立。[异步处理器](../../library/std/tests/test_async_handler.cf)可在第一次直接等待之前保存需要的数据，取消时释放帧内资源。[嵌套字段跟踪](../../coffee/own/tests/test_transfer_nested.cf)也覆盖整对象的隐式转移和 `take`。索引与函数返回的聚合值仍需额外分析。

静态客户端可以让导入的资源类跨过 `await`。在任务定义之前，显式导入类和返回该类的库函数，两者都可使用 `as` 别名。编译器根据已校验的 CFL2 目录确认类布局和所有权。普通类无需自定义析构钩子。类或其子对象声明了释放绑定时，仍须提供对应实现。仅有 C 声明、借用参数或未导入的类都不足以证明所有权。

[示例](../../coffee/ir/tests/portable/client/frame_client.cf)同时运行两个持有 [Bundle](../../coffee/ir/tests/portable/frame_fields.cf) 的任务。正常完成时把资源移交给库，取消、调度失败和任务销毁时只清理帧里仍持有的资源。

[克隆嵌套字段](../../coffee/own/tests/test_projected_transfer.cf)时，局部所有者保留克隆当时每条可变借用的来源。后续重绑定原对象不会改写副本。借用与写入冲突时仍报告 E401，独立的兄弟字段可以继续使用。

## 一个能看出清理时机的例子

沿用[资源契约测试](../../coffee/ir/tests/test_resource_contract.cf#L40)的十进制析构日志。每次从 `log = 0` 开始。失败时，返回值记录处理器看到的日志，调用者还能读到函数退出后的日志。

```coffee
let log = 0

class Guard:
    n: int
    def __drop__(self):
        log = log * 10 + self.n

def hand_off(take g: Guard) -> void:
    return

def probe(p: &int) -> int raises Error:
    if *p == 0:
        raise Error(40)
    return *p

def run(send: bool, n: int) -> int:
    let a = Guard(n=1)
    try:
        let b = Guard(n=2)
        if send:
            hand_off(a)
        return probe(&n)
    except Error as err:
        return err.code + log
```

| 调用 | 谁释放 `a` | 处理器读到的 `log` | 实测返回值 | 返回后实测 `log` |
|---|---|---:|---:|---:|
| `run(True, 7)` | `hand_off` | — | 7 | 12 |
| `run(False, 7)` | `run` | — | 7 | 21 |
| `run(True, 0)` | `hand_off` | 12 | 52 | 12 |
| `run(False, 0)` | `run` | 2 | 42 | 21 |

最后一行最能区分实现。失败时只退出 `try` 内层，先释放 `b`。处理器算出 `40 + 2` 后才释放 `err` 和 `a`。若提前清空整个函数，最终日志仍是 21，返回值却成了 61。

**基线实测（2026-12-13，Linux x86-64）。** 在 `target/join/ownership` 原样提取上面的代码，追加 Coffee 测试入口。每次清零日志，调用 `run`，打印并核对返回值和最终日志，失败项数作为退出码。用 `target/coffee-seed/coffee2`（SHA-256 前缀 `d8e9415fda01`）加 `-I "$root/library" -j 1 --verify --emit-ir`，其中 `root` 是仓库根目录。`-O0` 和 `-O1` 均编译成功，各通过 4/4，退出码均为 0。处理器读数由返回值减去错误码 40 得出。

## 现状：同一路径，两张图

| 位置 | Flow 的事件图 | Lower 的 SSA 图 |
|---|---|---|
| `if send` | [if_stmt](../../coffee/own/src/own.cf#L861) 的假边直达汇合点。真边有 `Consume(a)`，此后无人读 `a`，允许隐式移动 | [if_stmt](../../coffee/ir/src/lower.cf#L1963) 还建一个空的假分支。真边把 `a` 的持有标志写成 0，假边保留 1。[read_var](../../coffee/ir/src/lower.cf#L609) 可用块参数合并两值 |
| `probe(&n)` | [call](../../coffee/own/src/own.cf#L592) 结束这次调用的实参借用。依被调签名的 `effect` 分出成功和失败边，`try` 内没有 `?` 也一样 | [checked_call](../../coffee/ir/src/lower.cf#L2151) 传入清零的错误槽，调用后检测指针。只有成功边可使用结果 |
| 成功返回 | [Return](../../coffee/own/src/own.cf#L774) 结束语句，逆序发出离开所有作用域的事件 | [返回路径](../../coffee/ir/src/lower.cf#L1794)先保住结果，清临时值，释放 `b`，再按标志决定是否释放 `a` |
| 失败转入处理器 | [error_exit](../../coffee/own/src/own.cf#L708) 只退到 `handler_depth`。`a` 的混合状态流入处理器，`err` 的声明键是 `Try` 节点 | [route_error](../../coffee/ir/src/lower.cf#L2176) 退到 `rescue_mark`，把错误指针写入处理器变量再跳转。[drop_var](../../coffee/ir/src/lower.cf#L3570) 遇到非常量标志还会拆块 |

实测 `-O0` 中，真、假分支分别把 0、1 传给同一个块参数，成功返回和处理器返回都用它判断是否释放 `a`。`-O1` 把 Guard 析构展开为日志更新，失败边先写入 `b` 的编号，再读日志计算返回值。只数 `drop` 指令会漏掉这些效果。

Flow 的深度计入普通绑定，Lower 的标记只计入登记清理的持有者。块号、栈深和边序号都不能直接对接。没有局部处理器时，Flow 的失败路径到此结束，Lower 还要区分向调用者写错误槽、调用 `@catch` 和入口退出。

### 现有结果能证明什么

[前向求解](../../coffee/own/src/own.cf)沿建图时进入各块的顺序处理待办，让分支先于汇合块运行。这个顺序只负责调度，状态仍按控制流边传播。每块只进入一次，尾块的下一项回到入口。首次到达或输入增长时标记为待处理，多条边可共用一次计算。回边可重新安排已处理的块，全部稳定后仍按原块号报告诊断。见[跳出循环和继续循环的对照](../../coffee/own/tests/test_liveness.cf)。

- [live_at](../../coffee/own/src/own.cf#L995) 查后续读取。[step](../../coffee/own/src/own.cf#L1293) 仅在隐式 `Consume` 后变量不再活跃时置 `moved_at[名字节点]`。改写成 `hand_off(take a)` 后，[显式 Move](../../coffee/own/src/own.cf#L530) 同样转移持有权，却不置这一位。零不能解释成借用。
- [solve](../../coffee/own/src/own.cf#L1425) 在汇合处按位或。变量状态 1、2、4 分别表示可用、已移走、已删除。[Scope](../../coffee/own/src/own.cf#L1404) 再把后两种合成一位，按声明累计到 `exit_of`。本例预期 `a=3`、`b=1`、`err=1`。3 既可能来自同一出口的两条前驱，也可能来自两个各自确定的出口。0 没有可用证据。即使为 1，借入的参数也未必归本函数释放。
- [origins](../../coffee/own/src/own.cf#L1131) 用返回来源掩码筛选接收者和实参，再合并可能的借用来源。[未知调用和超出掩码的输入](../../coffee/own/src/own.cf#L45)保守纳入。来源集合不能证明地址互不别名，也不能决定是否分配栈槽。

## 第一步已实现，按函数范围复用取址位置

[Flow 正式检查](../../coffee/own/src/own.cf#L1675) 在 `infer_results` 之后本就要遍历整棵类型化树。它顺手把直接 `&名字` 和 `&mut 名字` 的一元节点按序写进 [AddrFacts](../../coffee/own/src/own.cf#L1629)，包括隐式借用和死代码。完整遍历在 `site[n]` 写入树的节点总数。即使没有取址，也能区分已检查的空表与缺失记录。只查诊断的 `check_own` 不收集位置。

[lower_prepared](../../coffee/ir/src/drive.cf#L244) 对普通函数、方法和供其他单元内联的正文只读借用同一份索引。[indexed_addr](../../coffee/ir/src/lower.cf#L2836) 二分定位原扫描区间的起点，只访问区间内的候选项。类中最后一个方法可能没有后继节点。索引和回退扫描均以函数结束处的源码字节偏移过滤后续取址，保留记号编号位于 EOF 之后的插值内借用。这样，增量解析是否跳过后续函数都不会影响该方法内同名局部变量的栈槽选择。共享字符串仍传句柄，可变字符串仍可取槽，调试变量仍按 `dbg_vars` 入槽。没有取址名或表示无需查询时省去临时名字构造。

索引只随同一份未改写的 `Prep` 使用。树的存储标识或节点数不符、表被截短、缺少已类型化的函数或正文、候选形态或类型不符时，在生成该函数前整段[回退扫描](../../coffee/ir/src/lower.cf#L2825)。泛型实例和排队的嵌套函数仍直接扫描。原地等长改写无法靠存储标识发现，改写者须重新准备或清空索引。没有交接 `moved_at`、`exit_of` 或清理职责。

当时的[定向回归](../../coffee/ir/tests/test_addr_handoff.cf)逐字节比对了索引查询与强制扫描生成的 IR 模块和目标文件，并执行上表四组断言。隐式移动、显式 `take`、两者在后续实参失败时的清理、泛型整数和字符串实例均通过 `-O0`、`-O1`。另查调试变量、失效回退和同一份 `Prep` 的跨单元复用。Linux x86-64 固定展开输入（`test_auto_borrow.cf`，214169 个节点，540 个取址位置，索引缓冲区 8192 字节），单进程交错各 5 次，Flow 与未优化 Lower 合计中位数从 378 ms 降至 369 ms。这组测量不含机器码生成或链接。

## 后续提案，按声明定位移动与出口

等 [infer_results](../../coffee/own/src/own.cf#L1522) 迭代结束，只记录正式检查的结果。建图时收集取址，覆盖 Lower 仍会访问的死代码。求解稳定后，在最后一次遍历可达块时收集移动与出口。进入下一函数前，将局部编号换成同一棵树上的函数、声明节点和绑定序号。前端成功后由 `Prep` 发布只读记录，释放活跃集、入口状态和借用矩阵。

| 记录 | 如何产生 | Lower 可以省掉什么 |
|---|---|---|
| 取址与来源 | 在[类型检查补入借用](../../coffee/types/src/typer.cf#L786)后，按声明记录直接 `&名字` 的共享或可变取址。返回来源另存函数参数掩码，保留未知值 | 用声明键进一步替代 [scan_addr、is_addr](../../coffee/ir/src/lower.cf#L2825) 的扫描和按名匹配，避免混淆同名绑定。来源掩码只用于核对引用转发。仍由 `bind_var` 和 [borrow](../../coffee/ir/src/lower.cf#L1722) 决定表示，例如 `&n` 需要槽，共享字符串借用可直接传句柄 |
| 值的使用 | 用表达式、操作数角色和声明键区分隐式移动、显式移动、只读借用、可变借用。显式 `take` 的外层与内部名字只记一次转移 | 对已确认的局部资源直接定位持有者并清标志，省去 [consume](../../coffee/ir/src/lower.cf#L3602) 再查名字、判断是否移动。没有记录时沿用原逻辑 |
| 退出与清理 | [leave_scopes](../../coffee/own/src/own.cf#L245) 当前给 `Scope` 填的节点是 -1。建图时补上退出节点、边的种类和目标作用域。嵌套调用各用自己的调用节点。报告时按逆序记录每个声明在该出口的状态 | 与实际清理栈核对后，确定持有就释放，确定已转移或删除就跳过，混合状态沿用 SSA 标志。本例 `b` 可直接释放，`a` 在两个返回点都要保留条件 |

**先按函数核对覆盖，再省标志。** 只让初始化完整、无重赋值和提前删除、所有出口都能映射的简单局部参与。仅替换出口判断时仍要保留标志写入。要彻底省掉标志，需把[清理栈登记](../../coffee/ir/src/lower.cf#L3546)与标志分配分开，否则 `v_flag < 0` 会让现有 `drop_var` 直接返回。

记录只对同一版类型化函数体和实例有效。[跨单元内联](../../coffee/ir/src/drive.cf#L244)也要核对版本。缺少对应正文、泛型尚未替换、绑定不唯一或出口不全时，整函数走原路径。若生成中才发现矛盾，丢弃该函数草稿及其副作用后重建。并行生成 SSA 时可先留出清理位置，待事实齐备、清理边接好后再封闭相关汇合块。缓存和[缩短 AST 生命周期](short-ast.md)都不能延长裸节点号的有效期。

## 后续共享仍需保持的反例与验收

1. **先只记录，不改变生成结果。** 用 [own_probe](../../coffee/own/src/own_probe.cf) 和[出口断言](../../coffee/own/tests/test_error_flow.cf#L41)检查移动位置、出口三态和诊断。逐个出口比对预测的清理序列和原 Lower 的标志。再用[原生测试入口](../../coffee/ir/src/drive.cf#L361)保留上表四组断言，对照启用前后的 IR 和执行结果。
2. **把失败移入后续实参。** 给 `hand_off` 增加第二个 `int` 形参，真分支调用 `hand_off(a, probe(&n))`。`n=0` 时 `a` 已移走，外层调用尚未发生。[protect](../../coffee/ir/src/lower.cf#L2140) 暂存的值必须先于 `b` 释放。若外层调用已发出，责任已交给被调方。核对[错误流](../../coffee/own/tests/test_error_flow.cf#L32)和[实参、半成品与重抛](../../coffee/ir/tests/test_propagation.cf#L22)。临时值、未交付实参、部分构造字段和[错误子类收窄](../../coffee/ir/tests/test_typed_errors.cf)仍由 Lower 处理。
3. **反向检验。** 保持[回边与重赋值](../../coffee/own/tests/test_flow.cf)、[隐式借用](../../coffee/ir/tests/test_auto_borrow.cf)、[返回来源](../../coffee/own/tests/test_origins.cf)和[处理器引用逃逸 E400](../../coffee/own/tests/test_error_flow.cf#L47)的结果及诊断位置。另查数组复制和数组借给切片。[st_own](../../coffee/types/src/storage.cf#L256) 按元素分类，[sink](../../coffee/ir/src/lower.cf#L1914) 与 `consume` 还区分表示和目标类型，不能用移动位直接替换。
4. **分步衡量收益。** 固定输入、工具和 `-j 1`，依次启用取址、移动、出口复用。记录跳过的扫描节点、名字查找、标志和条件块，另记回退函数数、记录字节数、Flow 与 Lower 分段耗时和峰值内存。任何错误路径、析构顺序或诊断差异都阻止启用。若只减少中间计数而编译时间和内存均无改善，就保留原路径。
