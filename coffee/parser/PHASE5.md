# 第 5 阶段解析报告

## 交给后续阶段的 AST

| 输入 | 解析结果 |
| --- | --- |
| `x: T`、`mut x: T`、`take x: T` | `Nk.Param.pd` 依次为 -1、1、2。`tok` 仍指向名字，`pa` 仍指向类型。 |
| `self`、`mut self` | `Nk.SelfParam.pd` 依次为 -1、1。接口方法也支持 `mut self`。 |
| `User(name=expr)` | `Nk.StructLit.pa` 指向名字，`child` 串联 `FieldInit`，与花括号构造共用字段解析。 |
| `File.open()`、`panic(expr)` | `Nk.Call.pa` 分别指向点号 `Member` 和普通 `Name`。 |
| `Json.parse<Config>(text)?` | `Nk.Call.pb` 指向 `Config` 的 `TypeRef`，`child` 只含实参，`pd=1` 仍表示传播。无类型实参时 `pb=-1`。 |
| `with expr as file:` | 直接生成 `Nk.Block`，首个子节点为 `Let(pa=file 的 token, pb=-1, pc=expr)`，其 `next` 接原块内语句。普通转换和初始化表达式中的转换保留 `Nk.Cast`。 |
| `x = expr`、`x += expr` | `Nk.Assign.pd` 分别为 1、-1。隐式声明还需判断左侧为 `Nk.Name` 且尚未绑定，字段或索引赋值也可有 `pd=1`。 |

只有直接按名称调用、且首个实参以 `标识符=` 开头时，解析器才会把实参解析成字段列表。后续实参也必须命名。`User()`、`User(x)`、`f(x == y)` 仍按普通调用解析。
显式泛型调用目前接受一个类型实参，要求名字紧接 `<`、闭合的 `>` 紧接 `(`。因此 `a < b > (c)` 仍是比较，`a<b>(c)` 解析为调用。
嵌套类型的最后一个 `>` 与外层共用 `>>` 时，类型范围包含该 token。树形打印在被调用者和实参之间输出类型节点 `t`。

## 定向验证

2026-12-12 在 `target/parallel/syntax5/tree` 解开 `git archive HEAD`（`ebaf777`），仅覆盖本次改动的解析器 Coffee 源码和测试。
`TMPDIR`、`TMP`、`TEMP` 指向仓库内 `target/parallel/syntax5` 的绝对路径。
两批测试均使用仓库现有的 `target/v4/final/tea test`，用 `--compiler` 指向同目录的 `coffee2`，并发度为 `-j 1`。

| 程序 | 结果 |
| --- | --- |
| `test_errors`、`test_expr`、`test_modern`、`test_interfaces`、`test_exceptions`、`test_items`、`test_stmt`、`test_recover`、`test_regress` | 9/9 通过 |
| `test_syntax5` | 1/1 通过 |

测试结果保存在 `target/parallel/syntax5/tree/coffee/parser/target/test/<程序>/`，各有 `compile.log`、`run.log` 和值为 0 的 `status`。
以上是集成前的解析器结果。sema、types、own 和 IR 已接入独立的 `Nk.Block`，默认借用、静态方法解析、隐式声明、作用域清理和错误传播的运行验证见[集成记录](../../docs/explanation/status.md)。

## File 集成用例

`library/std/src/fs.cf` 新增只读 `File`。`File.open(path: str) -> File raises Error` 复用 `file_open_mode`，拒绝含 NUL 的路径。`read(self) -> str raises Error` 从当前偏移读到 EOF，再读返回空串。打开和读取错误分别沿用 `IoCode.Open`、`IoCode.Read`。`__drop__(self) -> void` 调用一次 `sys_close`，忽略关闭失败以保留原错误。已有 `read_file` 仍会报告关闭失败。

在同一归档副本中仅追加覆盖 `library/std/src/fs.cf` 和 `library/std/tests/test_file.cf`，使用相同的 v4 工具和 `-j 1`。以下路径相对 `target/parallel/syntax5/tree`，三项 `status` 均为 0。

| 证据目录 | 检查内容 |
| --- | --- |
| `library/std/target/test/test_fs/` | 既有文件读写和错误处理回归通过。 |
| `coffee/parser/target/test/check_file_parse/` | 临时 Coffee 程序用新解析器读取 `fs.cf` 和 `test_file.cf`，分别得到 242、222 个节点，解析错误均为 0。 |
| `library/std/target/test/check_file_api/` | 临时 Coffee 程序用 v4 的 `File::open` 和显式 `__drop__()` 验证读取、EOF、关闭后描述符复用、NUL 路径及目录读取错误。 |

两个临时程序仅保存在隔离副本对应的 `tests/` 目录。2026-12-13 集成后，[test_file.cf](../../library/std/tests/test_file.cf) 在 Linux 通过。测试使用 `File.open`、`with` 和普通局部变量，通过最低空闲描述符是否复用检查正常退出、提前返回和抛错时的自动关闭。描述符复用无法单独证明关闭次数。[资源契约测试](../ir/tests/test_resource_contract.cf) 另行检查析构和禁止复制的规则。
