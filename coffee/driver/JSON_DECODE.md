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

class Tree<T>:
    value: T
    children: buf<Tree<T>>

def forest(text: str) -> buf<Tree<str>> raises Error:
    return Json.parse<buf<Tree<str>>>(text)?
```

`forest` 可以解析 `[{"value":"leaf","children":[]}]`。即使是叶子节点，也要把 `children` 写成空数组。省略这个字段会报 `Missing`，填 `null` 会报 `Type`。

## 生成规则

字段和数组元素支持 `i8`、`u8`、`i16`、`u16`、`i32`、`u32`。解码器先用 `int` 读取并检查范围，越界时报告 `JsonCode.Range` 和字段名或下标。见[窄整数测试](tests/json_decode/narrow.cf)。

`main.cf` 通过 `flatten_with_scope` 保留模块表，用 `parse_flattened` 解析展开后的程序。`specialize_calls` 先处理局部类重名，再调用 `expand_json_calls`。普通编译、CFL2、增量编译和语料检查复用同一棵树，只对追加的解码函数做词法分析和解析。`--emit-flat` 按原字节位置输出替换结果和辅助函数源码。

生成专用解码函数时，驱动把 `Nk.Call.pa` 从成员访问切换到已有的名字节点，将该记号指向辅助函数名并清空 `pb`。实参节点、错误传播标记和调用位置保持不变。复合赋值可能为同一记号创建两个调用节点，两处都要更新，拼写只替换一次。见[解析复用测试](tests/test_parse_reuse.cf)。

`json_decode.cf` 识别 `Nk.Call.pb` 中有显式类型、被调用者为 `Json.parse` 的调用。按 `Json` 定义所在的源文件，用 `ModuleScope.symbol_for` 分别取得各读取器的实际名字。支持导入别名和模块私有前缀。读取器缺失时报告原字段位置，避免误用其他模块的同名函数。

生成器只替换调用的函数名和类型实参，保留原实参列表、后缀和 `?`。表达式只求值一次。每个 JSON 模块和具体目标类型的组合共用一个普通函数。紧邻的 `>>` 可同时结束泛型实参和调用类型列表。以未改名的读取器为例，内层函数形如

```coffee
def __cf_json_1_parse_Endpoint(text: str) -> Endpoint raises Error:
    let v0 = json_field_str(&text, "host")?
    let v1 = json_field_int(&text, "port")?
    return Endpoint(host=take v0, port=v1)
```

嵌套字段先调用 `json_field_object`，再把结果传给内层函数。各次读取按字段声明顺序执行，成功的值先绑定到局部变量，最后构造对象。生成的函数追加到独立的源文件段，供增量编译识别。读取器会按字段重新扫描对象，宽对象的开销随字段数增加。

## 数组、泛型与递归

- 根或字段均可为 `buf<T>` 或 `[T; N]`。元素可以是四种标量、普通类、具体泛型类或数组。数组字段先用 `json_field_array` 取原文，再与根数组一样通过 [json_array](../../library/std/JSON.md) 校验并索引元素。
- `buf<T>` 按实际元素数分配，定长数组要求输入恰好有 N 项。N 为正十进制整数字面量，长度和单个数组的存储字节数须能用有符号 64 位整数表示。两者都用类型别名为复合元素创建零初始化的 `buf<T>`，在有界循环中依次读取。定长路径的分配和循环都直接用 N。
- 每次读取成功后才将元素移入缓冲区。若读取失败，`?` 沿正常路径析构局部变量，缓冲区释放已写入的资源并跳过空槽。变长数组直接返回缓冲区。定长数组只在全部写入后执行 `return (take result) as [T; N]`，沿用同一个分配块。拒绝遮蔽 `new_buf` 的解码和带自定义析构器的元素。
- 每种定长数组只生成一个解码循环。后端的资源数组复制和析构也复用缓冲区的计数循环。正常解码无需额外克隆或取得裸地址。
- 生成器将顶层类放入独立的类型表，用编译器的 `Reader` 读取类型、`subst_env` 代入当前类的实参。支持多参数及嵌套实例化，`Box<Box<int>>` 和 `Box<int>` 使用不同函数。构造表达式写作 `Box(value=...)`，由编译器从字段推断类型参数。
- 生成必填字段和定长数组时检查当前路径上的具体类型。变长数组先登记函数名，等当前必填路径完成后再展开元素。因此每个递归环都必须经过至少一个可为空的 `buf<T>`。自引用、互相引用、泛型递归均遵循此规则。只有必填字段的环会被拒绝，即使同一模型另有数组字段。
- 生成路径和类型嵌套设 128 层上限，单次类型展开还检查约 16 KiB 的拼写预算，防止泛型实参无限增长。输入的运行时深度由标准库另行检查，根容器也计一层。

## 边界

- 只接受一个文本实参及一个显式目标类型。根必须是数组或有字段的顶层普通类。字段和元素支持 `str`、`int`、`float`、`bool`、嵌套类和数组。拒绝定义了 `__drop__` 的类，以免从外部输入构造需要释放的句柄。其余方法不参与解码。
- 拒绝空类、继承、接口、packed 类、未具体化的泛型、引用、枚举、用户类型别名和定宽数值。`[T]` 是借用切片，解码结果需要持有元素存储，请使用 `buf<T>`。
- 传播读取器的原始 `Error`。错误处理、实参类型和返回类型仍由后续编译阶段检查。生成仅在驱动入口执行。

## 相关测试

| 测试文件 | 覆盖内容 |
| --- | --- |
| [test_json_decode.cf](tests/test_json_decode.cf) | 模块符号绑定、重复调用去重、读取器缺失、泛型实参数量、必填环和无限增长的泛型 |
| [config.cf](tests/json_decode/config.cf) | 导入别名、四种标量、嵌套对象、实参只求值一次、内层缺键和同名读取器 |
| [models.cf](tests/json_decode/models.cf) | 定长与变长数组、嵌套泛型、递归树、间接递归及部分读取后出错 |
| [arrays.cf](tests/json_decode/arrays.cf) | 4096 个整数、1025 个字符串、泛型二维数组、定长与变长数组互嵌及部分失败清理 |
| [test_config.cf](tests/test_config.cf) | 标准库配置示例及文件和解码错误处理 |

`test_json_decode.cf` 会编译并执行 `config.cf`、`models.cf` 和 `arrays.cf`，另用 `--emit-flat` 检查 65536 项的定长解码器仍只生成一个短循环。运行测试时，确保 PATH 中的 `coffee2` 与 `tea test --compiler` 指定的驱动一致。部分用例会通过 PATH 再次调用编译器。
