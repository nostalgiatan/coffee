# 模块导入、隔离与冲突诊断

## Coffee 模块导入

按名称导入、通配符导入和模块别名都在当前源文件中绑定名字。`from libc import write of c` 从 C 库导入函数。`of c` 要求库名只有一段，符号列表不能为空，也不能用通配符。

```coffee
from std.fs import File
from std.json import Json, json_field_str as field
from std import print, println as line
from app.tools.format import title as heading, subtitle
from helpers import *
import app.tools.format as fmt
```

| 写法 | 查找位置 |
| --- | --- |
| `from std import print` | 标准库目录下的 `std.cf` |
| `from std.fs import File`、`from std.json import Json` | 分别为标准库目录下的 `fs.cf`、`json.cf` |
| `from app.tools.format import title` | 在导入者目录、各 `-I` 目录、入口目录中依次查找 `app/tools/format.cf` |

`std` 和 `std.*` 优先按命令行顺序查询 `-I`。指向 `std/src` 的目录直接使用，其他目录下查找 `std/src`，最后尝试当前工作目录下的 `library/std/src`。因此从仓库根启动无需另加路径，在其他目录可用 `-I <仓库>/library` 或 `-I <仓库>/library/std/src`。同目录的普通 `fs.cf` 不会代替标准库。找到文件后，以它所在的实际目录解析内部依赖。

`from` 和 `import` 在导入行中按上下文识别，不增加词法关键字。`src/module_import.cf` 检查单行顶层路径和名字列表。支持逐名 `as` 和行尾注释。通配符必须单独使用，模块导入必须提供别名。不支持相对点号、括号列表或尾逗号。

### 按需提供 print

`print("hello")` 可以省略导入。展开器处理完显式依赖和顶层声明后，只为有未绑定直接调用的文件补上标准库 `print`，多个文件共用同一个 `std.cf`。同名声明、显式绑定、已识别的局部遮蔽优先。注释、普通字符串、`obj.print(...)`、`T.print(...)` 和单独引用函数值不会触发加载。没有此类调用的自举代码无需提供标准库。需要隐式导入却找不到 `std` 时，诊断指向首次调用所在的源文件和行。

### 取得改写后的符号

需要合成调用的驱动代码可以保留本次展开的作用域。下例中的 `0` 是入口文件编号，`"Json"` 是该文件中的局部绑定名。写了 `Json as J` 时用 `"J"`。

```coffee
let scope = new_module_scope()
fl.flatten_with_scope(&src, &dir, &name, &mut scope)
if fl.errs == 0:
    let dest = scope.target_for(0, "Json")
    let helper = scope.symbol_for(dest, "json_field_str")
```

`target_for` 在找不到绑定时返回 `-1`。如果已经定位到类声明，可直接用 `fl.unit_of_line` 取得声明文件编号。`symbol_for` 按声明原名查询，返回与正文改写共用同一规则的 `Txt`，无此声明时为空。选择性导入的实测结果为 `__cfm4_Json` 和 `__cfm4_json_field_str`。编号取决于依赖遍历顺序，原文已有 `__cfm` 时前缀还会增加下划线。开放导入、名字冲突和 C 导出也会影响单个声明的拼写，生成代码应逐个查询。

## 别名和通配符

两个模块都声明 `value`、`Box` 或内部辅助函数时，可以分别限定名称。

```coffee
import left as a
import right as b

def main() -> int:
    let x: a.Box = a.Box(value=a.value())
    let y: b.Box = b.Box(value=b.value())
    return x.value + y.value
```

- `import left as a` 只把模块别名绑定到当前文件。`a.value` 必须由 `left.cf` 自己声明，不能回退到入口文件或其他依赖中的同名声明。
- `from left import value as first, helper as h` 和 `from right import value as second` 分别绑定到原声明。入口仍可定义自己的 `value`。重复绑定同一目标可以复用，同一个局部名字指向不同目标则报错。
- `from left import *` 开放整个模块。自举代码依赖唯一名字在平铺文本中的可见性。如果两个开放导入引入同名声明，请改用不同模块别名或选择性导入。
- `from lib import … of c` 行保留，`c def` 保持外部名。两个文件导出同名 C 符号时，Coffee 别名不能消除 ABI 冲突。

## 实现与诊断

`src/flat.cf` 以解析出的路径登记源文件，入口也登记。去重时用 `getcwd` 取得进程当前目录，将相对路径与绝对路径统一，忽略重复分隔符和 `.`，保留 `..`，不解析符号链接。如果取不到当前目录，仍按相对路径去重。诊断保留首次加载的路径。重复导入仍记录绑定，正文只展开一次。进入和返回文件时保留原行号映射。

`src/module_scope.cf` 在依赖收集结束后索引顶层声明，再逐文件绑定。需要隔离的声明、内部调用、类型引用及外部引用统一使用带源文件编号的内部名。生成前检查前缀是否已在原文出现。普通、无冲突的开放导入跳过改写。`src/alias.cf` 处理局部遮蔽和插值表达式，并为只传一段文本的旧调用方保留 `renamed_aliases`。

冲突和缺失成员计入 `Flat.errs`，驱动在进入语义分析前停止。下列行来自预期失败用例的运行日志。

```text
./wrapper.cf:2: error: conflicting binding 'u' (also at ./wrapper.cf:1), use distinct aliases
entry.cf:4: error: ambiguous name 'shared', use a module alias
entry.cf:5: error: module './one.cf' has no declaration 'other'
./api_b.cf:1: error: conflicting C export 'api_value'
```

## 2026-12-13 · v6 定向验证

在 `target/v6/imports/live` 隔离复制工作区源码。用双语法 bridge 编译迁移后的驱动，再由新驱动自举。两次均用 `--static -j 1`，产物逐字节一致。自举展开测试覆盖 108 个源文件，展开结果与命令行 `--emit-flat` 一致。

直接编译运行 driver 的 `test_modules`、`test_modules_from`、`test_modules_bootstrap`、`test_driver`、`test_json_decode`，parser 的 `test_items` 以及 sema、compat 的 `test_imports`，8 个测试文件通过。标准库用例使用工作区已迁移可变借用的 `io.cf`、`json.cf`、`sys.cf`。覆盖旧模块导入拒绝、连续通配符和点分模块别名。另用 Coffee 导出 `twice`，通过 `demo.cfc` 和 `demo.o` 静态链接调用，确认展开文本保留 `from demo import twice of c` 且程序退出码为 0。未刷新种子。

## 2026-12-12 · v5 定向验证

在 `target/parallel/module5/v5` 用 `git archive HEAD` 隔离基线 `ebaf777f`。叠加本次 Coffee 模块文件、测试和当时的 v5 迁移依赖快照，含前端、所有权、IR、`cheader.cf`、`incr.cf` 及标准库 `fs`、`mem`、`sys`、`json`、`json_decimal`。保留归档版驱动入口。仅归档基线没有 `File` 和 `json.cf`，完整组合测试需要上述标准库。

将 `TMPDIR`、`TMP`、`TEMP` 都指向仓库下的 `target/parallel/module5` 绝对路径。将其 `bin` 和仓库 `target/v4/final` 放到 `PATH` 前两位。`bin/coffee2` 链接到现有 `target/v5/stage3`，供测试内的单任务编译和展开对照使用。从隔离副本的 `coffee/driver` 运行以下命令。

```text
tea test --compiler /home/nost/project/coffee/target/v5/stage3 -j 1 tests/test_modules_from.cf tests/test_modules.cf tests/test_modules_bootstrap.cf tests/test_driver.cf
```

结果为 **4 passed, 0 failed**，四份 `compile.log` 均为空。日志和退出状态在 `target/parallel/module5/v5/coffee/driver/target/test/<测试名>/`。

| 测试 | 验证证据 |
| --- | --- |
| `test_modules_from` | 9 组展开程序编译运行并比对输出，另有 7 项预期诊断。覆盖自动查找、两种 `-I`、嵌套路径、多名别名、重名遮蔽、混用去重和源行映射。构造参数标签及前缀避让按展开文本检查。 |
| `test_modules_from/module-fixtures/real_classes.cf` | 真实 `File.open` 读取 JSON，调用经别名导入的 `json_field_str`，隐式 `print` 输出 `coffee`。展开调用是 `__cfm9_print(__cfm4_json_field_str(&data, "label"))`。 |
| `test_modules_bootstrap` | 未提供标准库路径，107 个源文件、1,458,011 字节、0 个错误，与 stage3 的 `--emit-flat` 逐字节相同。 |
| `test_modules`、`test_driver` | 原有模块隔离、冲突、别名、嵌套类及文件处理回归通过。 |

验证直接调用本次的 `Flat`，由已有 stage3 编译展开结果。未构建新驱动、刷新种子或验收共享工作树中并行开发的 `Json.parse<T>` 生成逻辑。

## 第 7 阶段历史验证（基于 `14bc295`）

从仓库的 `target/parallel/module` 目录运行。将 `TMPDIR`、`TMP`、`TEMP` 都设为该目录绝对路径，将仓库的 `target/v3` 绝对路径放在 `PATH` 首位，供测试内的 `coffee2` 调用使用。单条命令如下。

```text
../../v3/tea test --compiler ../../v3/coffee2 -j 1 -I ../../../coffee/ir/src -I ../../../coffee/ld/src -I ../../../coffee/own/src -I ../../../coffee/types/src -I ../../../coffee/sema/src -I ../../../coffee/parser/src -I ../../../coffee/lexer/src -I ../../../coffee/driver/src ../../../coffee/driver/tests/test_modules.cf ../../../coffee/driver/tests/test_modules_bootstrap.cf ../../../coffee/driver/tests/test_driver.cf
```

最终结果为 **3 passed, 0 failed**。各测试的 `compile.log`、`run.log` 和 `status` 位于 `target/parallel/module/target/test/<测试名>/`，三个编译日志均为空。

| 测试 | 验证证据 |
| --- | --- |
| `test_modules.cf` | 直接调用新 `Flat.flatten`，由现有 `coffee2 -j 1` 编译并运行 8 组展开结果，覆盖同名函数、递归、全局变量、类、选择性导入、遮蔽、插值、生成名避让和同名不同目录依赖。另检查菱形依赖、入口回环、行映射、原样保留 C 导入，以及 11 个预期诊断。 |
| `test_modules_bootstrap.cf` | 同一工作树的 `driver/src/main.cf` 经新平铺器展开后，与现有 `coffee2 -j 1 --emit-flat` 对照，105 个源文件，1,414,645 字节，0 个错误，逐字节一致。字节数随并发源码改动而变，测试比较当次输出。 |
| `test_driver.cf` | 现有驱动回归通过，覆盖旧别名助手、嵌套类、文件和导入行识别。并发编辑期间曾在 `own.cf`、`lower.cf` 和 `diag_source.cf` 遇到编译失败，相关源码更新后复测通过。 |

## 边界

- 仍采用单行顶层导入和词法改写。没有独立编译、显式导出列表或严格的传递可见性检查。未限定调用有多处同名声明且没有本地绑定时主动报歧义，其余未绑定标识符仍交给前端。
- 局部遮蔽覆盖常规缩进块中的参数、`let`、`for` 和异常绑定。复杂嵌套声明、单行函数体、泛型参数同名及嵌套插值未做完整作用域验证。保留文件和行号，改名后的列偏移可能变化。
- 当时的路径键忽略重复分隔符和 `.` 分量，保留 `..`，没有解析符号链接或统一绝对和相对路径。
- 集成时补充了异常绑定遮蔽模块别名的编译运行用例。最终驱动测试 18 个文件全部通过。自举及跨目标验证见[集成记录](../../docs/explanation/status.md)。
