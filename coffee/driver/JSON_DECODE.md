# Json.parse 的前端生成

```coffee
from std.json import Json

class Endpoint:
    host: str
    port: int

class Config:
    server: Endpoint
    enabled: bool

def load(text: str) -> Config raises Error:
    return Json.parse<Config>(text)?
```

## 生成规则

`main.cf` 通过 `flatten_with_scope` 保留模块表。在扁平化解析和局部类重名处理之后、`--emit-flat` 和后续编译之前调用 `expand_json_calls`。仅当生成器改写了文本时再执行一次 `parse_bytes_flat`。

`json_decode.cf` 识别 `Nk.Call.pb` 中有显式类型、被调用者为 `Json.parse` 的调用。按 `Json` 定义所在的源文件，用 `ModuleScope.symbol_for` 分别取得各读取器的实际名字。支持导入别名和模块私有前缀。读取器缺失时报告原字段位置，避免误用其他模块的同名函数。

生成器只替换调用的函数名和类型实参，保留原实参列表、后缀和 `?`。表达式只求值一次。每个 JSON 模块和目标类的组合共用一个普通函数。以未改名的读取器为例，内层函数形如

```coffee
def __cf_json_1_parse_Endpoint(text: str) -> Endpoint raises Error:
    let v0 = json_field_str(&text, "host")?
    let v1 = json_field_int(&text, "port")?
    return Endpoint { host: take v0, port: v1 }
```

嵌套字段先调用 `json_field_object`，再把结果传给内层函数。各次读取按字段声明顺序执行，成功的值先绑定到局部变量，最后构造对象。生成的函数追加到独立的源文件段，供增量编译识别。读取器会按字段重新扫描对象，宽对象的开销随字段数增加。

## 边界

- 只接受一个文本实参及一个显式目标类型。目标为有字段的顶层普通类，支持 `str`、`int`、`float`、`bool` 和同样满足条件的嵌套类。拒绝定义了 `__drop__` 的类，以免从外部输入构造需要释放的句柄。其余方法不参与解码。
- 拒绝空类、继承、接口、泛型类、packed 类、递归对象、超过 128 层的对象，以及数组、引用、枚举、类型别名、定宽数值等不支持的字段类型。
- 传播读取器的原始 `Error`。错误处理、实参类型和返回类型仍由后续编译阶段检查。生成仅在驱动入口执行。

## 集成前的定向验证记录

集成后新增了析构类拒绝测试和[完整配置示例回归](tests/test_config.cf)。最终验证见[项目状态](../../docs/explanation/status.md)。

2026-12-12 在 `target/parallel/syntax5/decode` 解开 `git archive HEAD`（`ebaf777`），再从共享仓库复制当前编译器、标准库 Coffee 源码和两个专属测试，包括已迁移的 `mut self`。所有临时目录环境变量指向仓库内 `target/parallel/syntax5` 的绝对路径。

最初的 bridge 编译基线解析器冒烟测试时报告 E302。切换到指定的 `target/v5/stage3` 后，使用 `-j 1` 和 driver 包的 include 目录构建驱动。迁移过程中的中间副本曾因标准库和编译器方法缺少 `mut self` 报 E303。同步迁移后的源码并重建，最终结果如下。

| 验证 | 结果 |
| --- | --- |
| `tests/test_json_decode.cf` | 通过。检查模块和生成名冲突、重复调用去重、无关调用、同模块读取器缺失、实参数量及不支持类型的诊断。 |
| `tests/json_decode/config.cf` | 通过。真实 `std.json`、导入别名、四种标量、嵌套对象、输入只求值一次、内层缺失字段传播及局部同名读取器。 |
| 同一配置用例的 `--incremental` 冷构建 | 8 个单元编译，运行退出码 0。未验证二次缓存复用。 |

从隔离副本的 `coffee/driver` 运行 `tea test`，显式指定上述驱动为 `--compiler`，同时让 PATH 中的 `coffee2` 指向该驱动。参数为 `-j 1`、driver 包的 include 目录、`-I ../../library/std/src` 和上表的两个测试文件。测试程序仅在各自的 tea 运行目录内生成样本。

证据均在 `target/parallel/syntax5/`。驱动为 `driver-mut`，构建日志为 `decode-mut.log`，扁平化输出为 `config-mut.flat`，增量产物为 `config-mut-inc` 和 `config-mut-cache/`。两个测试的日志和退出码在 `decode/coffee/driver/target/test/{test_json_decode,config}/`，两份 `status` 都为 0。未刷新种子，未运行全量兼容测试。
