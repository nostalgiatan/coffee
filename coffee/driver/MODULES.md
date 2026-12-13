# 第 7 阶段 · 模块隔离与冲突诊断

2026-12-12，共享工作树基于 `14bc295`。实现与测试均为 Coffee。

## 导入约定

两个模块都声明 `value`、`Box` 或内部辅助函数时，可以分别限定名称。

```coffee
use left as a
use right as b

def main() -> int:
    let x: a.Box = a.Box { value: a.value() }
    let y: b.Box = b.Box { value: b.value() }
    return x.value + y.value
```

- `use left as a` 只把模块别名绑定到当前文件。`a.value` 必须由 `left.cf` 自己声明，不能回退到入口文件或其他依赖中的同名声明。
- `use value as first, helper as h in left` 和 `use value as second in right` 分别绑定到原声明。入口仍可定义自己的 `value`。重复绑定同一目标可以复用，同一个局部名字指向不同目标则报错。
- `use left` 和 `use * in left` 继续开放整个模块。普通自举代码依赖唯一名字在平铺文本中的可见性，保留这种行为。如果两个开放导入引入同名声明，请改用不同模块别名或选择性导入。
- `use … of c` 行保留，`c def` 保持外部名。两个文件导出同名 C 符号时，Coffee 别名不能消除 ABI 冲突。

## 实现与诊断

`src/flat.cf` 先查导入者所在目录，再按顺序查 `-I`。以解析出的路径登记源文件，入口也登记。重复导入仍记录绑定，正文只展开一次。进入和返回文件时保留原行号映射。

`src/module_scope.cf` 在依赖收集结束后索引顶层声明，再逐文件绑定。需要隔离的声明、内部调用、类型引用及外部引用统一使用带源文件编号的内部名。生成前检查前缀是否已在原文出现。普通、无冲突的开放导入跳过改写。`src/alias.cf` 处理局部遮蔽和插值表达式，并为只传一段文本的旧调用方保留 `renamed_aliases`。

冲突和缺失成员计入 `Flat.errs`，驱动在进入语义分析前停止。下列行来自预期失败用例的运行日志。

```text
./wrapper.cf:2: error: conflicting binding 'u' (also at ./wrapper.cf:1), use distinct aliases
entry.cf:4: error: ambiguous name 'shared', use a module alias
entry.cf:5: error: module './one.cf' has no declaration 'other'
./api_b.cf:1: error: conflicting C export 'api_value'
```

## 定向验证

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
- 路径键去掉开头的 `./`，没有解析符号链接、折叠所有 `..` 或统一绝对和相对路径。
- 集成时补充了异常绑定遮蔽模块别名的编译运行用例。最终驱动测试 18 个文件全部通过。自举及跨目标验证见[集成记录](../../docs/explanation/status.md)。
