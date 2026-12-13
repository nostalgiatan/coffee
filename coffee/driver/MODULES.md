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
let tokens = fl.flatten_with_scope(&src, &dir, &name, &mut scope)
if fl.errs == 0:
    let tree = parse_flattened(&fl.out, tokens)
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

普通构建识别导入时，词法分析从文件头开始，以识别块注释，只扫描至最后一条可能的导入行。[增量构建](INCREMENTAL.md)可复用原文件的导入记号，展开时仍会重新查找路径并绑定名字。

解析展开后的程序时，若模块绑定没有改变文本，`flatten_with_scope` 返回可直接使用的记号表。跳过绑定或已改写文本时返回空表，`parse_flattened` 对最终文本做词法分析。调用方在交给解析器之前应保持 `fl.out` 不变。

冲突和缺失成员计入 `Flat.errs`，驱动在进入语义分析前停止。下列行来自预期失败用例的运行日志。

```text
./wrapper.cf:2: error: conflicting binding 'u' (also at ./wrapper.cf:1), use distinct aliases
entry.cf:4: error: ambiguous name 'shared', use a module alias
entry.cf:5: error: module './one.cf' has no declaration 'other'
./api_b.cf:1: error: conflicting C export 'api_value'
```

## 边界

- 仍采用单行顶层导入和词法改写。没有独立编译、显式导出列表或严格的传递可见性检查。未限定调用有多处同名声明且没有本地绑定时主动报歧义，其余未绑定标识符仍交给前端。
- 局部遮蔽覆盖常规缩进块中的参数、`let`、`for` 和异常绑定。复杂嵌套声明、单行函数体、泛型参数同名及嵌套插值未做完整作用域验证。保留文件和行号，改名后的列偏移可能变化。

## 复现模块测试

按[驱动自举说明](README.md#bootstrap-on-linux)准备当前源码构建的 `coffee2` 和 `tea`，从仓库根目录运行。测试内部也直接调用 `coffee2`，因此 `PATH` 和 `--compiler` 要指向同一套工具。

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/driver && tea test --compiler "$W/coffee2" -j 1 \
    tests/test_modules.cf tests/test_modules_from.cf \
    tests/test_modules_bootstrap.cf tests/test_driver.cf)
```

预期 4 个测试文件全部通过。前两项编译运行展开后的程序，检查别名隔离、局部遮蔽、标准库查找、隐式 `print` 和预期诊断。`test_modules_bootstrap.cf` 要求 `Flat.flatten` 展开当前驱动入口时零错误，且结果与同一份源码的 `coffee2 --emit-flat` 逐字节一致。文件数和字节数随源码变化。`test_driver.cf` 检查导入行识别、别名、嵌套类和文件处理。

## 历史验证

- 早期模块回归和后续集成都验证了驱动源码展开的一致性。集成时补测了异常绑定仅在处理块内遮蔽模块别名，当时驱动套件的 18 个测试文件全部通过。
- 2026-12-12 的标准库实测通过 `File.open` 读取 JSON，经别名调用 `json_field_str`，再由隐式 `print` 输出 `coffee`。
- 2026-12-13 的 8 个定向测试文件全部通过，覆盖旧导入语法拒绝、连续通配符和点分模块别名。两次静态自举产物逐字节一致。另用 Coffee 导出 `twice`，确认展开保留 `from demo import twice of c`，通过 `demo.cfc` 和 `demo.o` 静态链接后程序退出码为 0。
