# 第 8 阶段 · 命令行诊断

## 如何读报错

下面的 `main` 在第 4 行调用了声明为 `raises Error` 的函数。调用从第 12 个字节开始。

```coffee
def risk() -> int raises Error:
    return 1
def main() -> int:
    return risk()
```

```text
entry.cf:4: type finding E113
  |     return risk()
  |            ^ column 12
  help: unhandled call or raise.
        Use 'try:' with 'except Error as err:', or @catch(handler).
        To propagate outside main, declare 'raises Error' on the caller and append '?' to the call.
```

**E113** 表示可能失败的调用缺少处理或传播，普通函数直接抛出了未声明的错误，或最近的处理器无法覆盖声明的错误类型。上例可以把 `main` 改为在本地处理。

```coffee
def main() -> int:
    try:
        return risk()
    except Error as err:
        return 1
```

也可以在调用函数前使用 `@catch(handler)`。普通 Coffee 函数可以在返回类型后声明
`raises Error`，再用 `return risk()?` 向上传播。问号必须紧跟调用的右括号。

**E114** 表示错误声明或传播无效。检查 `raises` 和 `except` 的类型是否为
`Error` 或其子类，移除不会抛错的调用后的 `?`。不要给 `main`、`c def`、无函数体的声明或
已有 `@catch` 的函数添加 `raises Error`。检查器将调用错误定位在调用开头，
将不合法的声明类型定位在类型名上。

**E115** 表示缺少可移植资源的宿主清理函数或签名不符。以 `Guard` 为例，在应用内定义带函数体的 `c def cf_release_Guard(value: int) -> void`。只声明函数、改用普通 `def` 或换成其他字段类型都会被拒绝。参见[完整示例](../ir/tests/portable/client/release_client.cf)。

**E302** 表示此处无法转移所有权。检查值是否借自调用者、后面是否仍要使用它。接管资源用 `take` 形参，需要独立副本时用 `clone`。

**E303** 提示检查借用冲突和只读参数。修改对象的函数应声明 `mut` 形参或 `mut self`。

另外提供缺少冒号或缩进、类型不匹配（E100）、参数数量错误（E103）、未定义或重复的名称
（E200、E201）、移动或释放后继续使用（E300、E301）的修复提示。

## 输出约定与边界

- 首行完整保留 `路径:行: 类别 E码` 或 `路径:行: parse error 数字`，继续写到标准输出。
  日志工具可以按原规则匹配整行。源码和 caret 行以 `  | ` 开头，提示以 `  help: ` 开头。
  非 CLI 调用保持原格式。`unsupported` 的 `, near '…'` 由调用者续写，保持单行。
- 行、列均从 1 起算。列号与词法器一致，按 UTF-8 字节计数。显示保留制表符，
  对常见中日韩宽字符和组合字符调整空白。复杂表情序列和不同终端的显示宽度可能有差异。
  过长的行在 caret 左右截取并加省略号，列号仍相对整行。CRLF 行末的 caret 放在回车之前。
- 文件名和行号来自现有扁平化映射。入口使用编译时读入的文本，导入文件在报错时按需重读，
  只缓存最近一个导入文件。若文件在编译中被改写，重读的文本可能变化。嵌套类、JSON 调用和
  CFL2 运行时重名处理会保留记号在扁平文本中的原始字节位置。模块别名改写后通过未改动的前缀或后缀
  还原列。没有完整的逐字节映射，无法对齐或读不到文件时展示
  编译器看到的行并标明 `flattened column`。缺少 token 或行映射时保留原来的位置回退，不猜测源码。
- 普通编译、`--emit-obj`、`--emit-ir`、`--emit-lib=runtime` 和增量编译共享该展示逻辑。
  `--emit-flat` 在前端检查前返回，仍只输出扁平文本。模块解析、找不到文件等扁平化阶段的报错
  以及链接器错误保持原样。未启用额外的调试信息生成，也未改变输出产物格式。

## 定向验证记录

2026-12-12 使用现有 `target/v3/tea test --compiler <仓库>/target/v3/coffee2 -j 1`，
工作目录与 `TMPDIR` 均为 `target/parallel/debug`。`PATH` 优先使用仓库的 `target/v3`，
`-I` 逐项指定 `coffee/{ir,ld,own,types,sema,parser,lexer,driver}/src` 的绝对路径。

| Coffee 测试 | 最终结果 | 覆盖范围 |
| --- | --- | --- |
| `tests/test_diagnostic.cf` | 通过，退出 0 | 当前源码的扁平化、解析、作用域与类型检查及诊断文本。覆盖 E113、E114、导入和别名、中文、CRLF、制表符、长行、无映射、未完成的首行及非 CLI 格式 |
| `tests/test_diagnostics.cf` | 通过，退出 0 | 原有的首行、位置和回退检查。其子进程使用已有 v3，覆盖普通、增量、对象和 CFL2 模式的旧版 CLI 行为 |

本地证据在 `target/parallel/debug/target/test/<测试名>/` 下的 `compile.log`、`run.log` 和
`status`。并发更新期间原有测试曾在 `own.cf` 报 E200，该文件更新后单独复测通过。
集成后，普通、增量、对象和 CFL2 四种模式均对缺少传播的调用返回 1，显示 E113、原始行和第 12 列，且未生成目标文件。驱动包的 18 个测试文件全部通过。没有发布或安装打包产物。
