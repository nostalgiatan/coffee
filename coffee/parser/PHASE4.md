# 第 4 阶段词法与解析报告

## 语法树约定

| 输入 | 解析结果 |
| --- | --- |
| `def f() -> int raises Error:` | 在 `Fn` 的子节点链末尾追加 `Nk.Raises`，其 `tok` 指向 `Error`。保留已有参数和 `Listener`，返回类型仍在 `Fn.pb`。 |
| `try:` 与 `except Error as err:` | `Nk.Try.pa` 和 `pb` 分别指向两个 `Block`，`pc` 是 `err` 的 token，`pd` 是 `Error` 的 token。 |
| `f()?` | `Nk.Call.pd = 1`，节点范围包含 `?`。普通调用保持 `pd = -1`。 |

记号表新增了 `Tk.Question`，排在 `Tk.SlashSlashEq` 后。`raises`、`try`、`except` 仍归为 `Tk.Ident`。
解析器根据源码中的字节位置检查 `?` 是否紧贴调用的右括号。`f() ?`、`(f())?`、`f()??` 以及非调用表达式后的问号都无法通过检查。
缺少处理块时，解析器记录错误并保留下一条语句。

## 定向验证

2026-12-12 使用仓库已有的 `target/v3/tea test`，指定 `--compiler` 为 `target/v3/coffee2`，并发度 `-j 1`。
两个包分别在 `target/parallel/parse/lexer`、`target/parallel/parse/parser` 下执行，
通过 `-I` 引入各自的源码目录和词法器源码目录。`TMPDIR` 指向仓库内的 `target/parallel/parse`。

| 包 | 定向测试程序 | 结果 |
| --- | --- | --- |
| lexer | `test_tokens`、`test_layout`、`test_errors` | 3/3 |
| parser | `test_exceptions`、`test_expr`、`test_stmt`、`test_items`、`test_modern`、`test_errors`、`test_recover`、`test_regress` | 8/8 |

接入解析逻辑前，首版 `test_exceptions` 退出码为 15。接入后退出码为 0，补充嵌套处理块和恢复用例后仍通过。
本地测试结果保存在 `target/parallel/parse/<包>/target/test/<测试程序>/`，包含 `compile.log`、`run.log` 和 `status`。
11 个最终 `status` 均为 0。

## 集成边界

解析器保存错误类型的标识符，具体类型是否合法、处理变量的作用域、`@catch` 与 `raises` 的组合约束以及跨调用传播行为由后续阶段验证。
本次未运行下游语义检查、代码生成或端到端异常用例，未做全量构建或刷新种子。
