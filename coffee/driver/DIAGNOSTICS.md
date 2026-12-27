# 第 8 阶段 · 命令行诊断

## Structured output

Run `tea check --json` or `coffee2 main.cf --diagnostics=json` to read the
[diagnostic stream](../../docs/reference/cli.md#source-diagnostics).
A missing Coffee module produces code 600 in category `import`. E100 lists
the expected and actual types. E300 and E301 can show where the program
moved or released a value. The [language server](../lsp/README.md#read-editor-diagnostics)
converts source positions to editor ranges. To see test status and captured
output, use `tea test --json`.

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

## How Tea reports a failed test

`tea test` reports one result per test file. A program returning 7 gets
`FAILED (exit 7)` followed by its own output. A compile failure gets
`FAILED (compile)` followed by the compiler report. Columns count UTF-8
bytes from one. In the [edit regression](tools/check-module-edits.sh)
the error sits between two aliases with different rewritten lengths.

```text
entry.cf:5: scope error E200
  |     return dep.value() + missing + pick()
  |                          ^ column 26
  help: undefined name. Check the spelling, declaration and imports.
```

A move error points to the next use. For example, after `let b = take a`,
a call to `len(a)` produces the following diagnostic.

```text
moved.cf:4: ownership finding E300
  |     return len(a)
  |                ^ column 16
  help: value already moved. Borrow it or clone it before the move if you need it again.
```

## 输出约定与边界

- 首行完整保留 `路径:行: 类别 E码` 或 `路径:行: parse error 数字`。普通编译写入标准输出，常驻会话把诊断写入标准错误。
  日志工具可以按原规则匹配整行。源码和 caret 行以 `  | ` 开头，提示以 `  help: ` 开头。
  非 CLI 调用保持原格式。`unsupported` 的 `, near '…'` 由调用者续写，保持单行。
- 行、列均从 1 起算。列号与词法器一致，按 UTF-8 字节计数。显示保留制表符，
  对常见中日韩宽字符和组合字符调整空白。复杂表情序列和不同终端的显示宽度可能有差异。
  过长的行在 caret 左右截取并加省略号，列号仍相对整行。CRLF 行末的 caret 放在回车之前。
- 文件名和行号来自源文件片段映射。入口使用编译时读入的文本，导入文件在报错时按需重读，
  只缓存最近一个导入文件。若文件在编译中被改写，重读的文本可能变化。嵌套类、JSON 调用和
  CFL2 运行时重名处理会保留记号在扁平文本中的原始字节位置。模块别名改写会保留每次替换的位置和长度。
  同一行多次替换时，诊断可以还原中间未改动的标识符所在列。原文和记录无法对齐或读不到文件时展示
  编译器看到的行并标明 `flattened column`。缺少 token 或行映射时保留原来的位置回退，不猜测源码。
- 普通编译、`--emit-obj`、`--emit-ir`、`--emit-lib=runtime` 和增量编译共享该展示逻辑。
  `--emit-flat` 在前端检查前返回，仍只输出扁平文本。模块解析、找不到文件等扁平化阶段的报错
  以及链接器错误保持原样。未启用额外的调试信息生成，也未改变输出产物格式。

## 定向验证记录

在 `coffee/driver` 目录使用同一次自举得到的工具，保持 `coffee2` 在 PATH 首位。

```sh
tea test --compiler "$(command -v coffee2)" -j 1 tests/test_diagnostic.cf tests/test_diagnostics.cf tests/test_diag_edits.cf
```

2026-12-15 的 Linux 驱动套件共通过 107 个测试文件。其中 [test_diagnostic.cf](tests/test_diagnostic.cf) 覆盖 E113、中文、制表符、长行和无映射情形。[test_diagnostics.cf](tests/test_diagnostics.cf) 覆盖普通、增量、对象和 CFL2 模式。[test_diag_edits.cf](tests/test_diag_edits.cf) 检查多次别名替换、CRLF、生成名称和不可用的位置信息。[连续编辑对照](tools/check-module-edits.sh)要求冷编译与常驻编译报告同一条原文和列号。
