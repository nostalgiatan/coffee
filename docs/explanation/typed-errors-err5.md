# Coffee 类型化错误与兼容性迁移验证

2026-12-12 的验证以 `ebaf777f4de4faba80dd89901298ef059dc229cd` 为基线。测试先用 `git archive HEAD` 建立隔离目录，再按集成进度复制相关 Coffee 源码。各次结果只适用于对应的源码快照，测试期间没有刷新种子。

## compat 迁移

| 文件 | 原 run.log 失败用例 | 修改的 raise | 保留的 compiles 用例 | c4 结果 |
| --- | ---: | ---: | ---: | --- |
| `coffee/compat/tests/test_error_handling.cf` | 25 | 28 | 37 | 通过 |
| `coffee/compat/tests/test_mir_cfg_rest.cf` | 2 | 2 | 39 | 通过 |

原日志在 `coffee/compat/target/test/<测试名>/run.log`。带扩展字段的子类改用括号内命名字段初始化，保留消息、详情、嵌套对象、计算表达式和五个整数字段。空子类的无参调用也显式初始化基类字段。沿用原有整数错误码，未指定时用 -1，`e` 为 0。子类显式声明 `message` 时同时填写该字段和基类 `note`，使基类处理器能读到原消息。MIR 的两个调用形式用例仍使用圆括号。

逐文件比对 HEAD 和迁移后的 `compiles` 用例名，名称、顺序及数量一致。没有改动测试框架或放宽类型检查。用 Coffee 编写的本地迁移工具保存在 `target/parallel/err5/c4/migrate.cf`，只处理隔离副本。

## 检查结果与边界

临时目录及 `TMPDIR` 均为项目持久盘下的 `target/parallel/err5`。在 `c4/coffee/compat` 运行现有 `target/v4/final/tea test`，指定仓库的 `target/v5/c4` 为编译器，使用 `-j 1 tests/test_error_handling.cf tests/test_mir_cfg_rest.cf`。同步 sema 的 `message` 别名规则后两文件均通过。证据在 `target/parallel/err5/c4/coffee/compat/target/test/<测试名>/` 的 `status`、`compile.log`、`run.log`。这 76 个用例验证编译到对象文件，未执行其中的程序。

前序分工的定向验证也在隔离副本完成。

- `effects.cf` 与 Typer 使用全局类行号加一。0 表示无可匹配的错误类。检查从实际类型沿父类链上行至内建 Error，位置参数构造要求沿途没有额外字段。父类解析复用 `Syms.find_class_row`，未单独验证不同模块同名父类的消歧。
- `c4` 下 `types/tests/test_items.cf` 通过。`ir/tests/test_typed_errors.cf` 的全局行号检查、9 个运行用例和 13 个诊断用例通过。IR 运行用例使用仓库原有的链接及消毒器流程，在沙箱外执行以避开 ptrace 对 LeakSanitizer 的限制。
- 隔离探针 `c4/coffee/ir/tests/test_err5_core.cf` 通过，覆盖局部处理器参数类型、两种 take 处理器的 E100、无效标记、循环继承和缺失父类。对应日志位于各包 `target/test/<测试名>/`。
- `stage3` 的 `test_catch.cf` 在嵌套处理器用例退出 1。探针确认退出局部作用域后名称查找返回 -1，Typer 已记录监听器参数类型。

## 2026-12-13 集成复验

IR 生成阶段直接读取类型检查器记录的处理器参数类型。嵌套处理器返回 13，带自身 `@catch` 的处理器将第二次错误交给后备函数并返回 42。直接和间接处理器循环均报 E100。[处理器回归](../../coffee/ir/tests/test_catch.cf)及上述类型、IR 和 compat 测试通过。
