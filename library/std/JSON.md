# JSON 对象字段与数组读取

`src/json.cf` 提供空类 `Json`、字段读取函数和数组索引。`Json.parse<Config>(text)?`、`Json.parse<buf<int>>(text)?` 等静态类型构造由[驱动生成](../../coffee/driver/JSON_DECODE.md)。这里实现字段与元素读取、格式校验和数值转换。

所有字段读取函数都接受 `(text: &str, key: &str)`，并声明 `raises Error`。函数只借用输入和键，所有权仍归调用方。返回的字符串有独立存储，输入释放后仍可使用。

| 函数 | 返回类型 | 接受的 JSON 值 |
| --- | --- | --- |
| `json_field_str` | `str` | 字符串，返回解码后的 UTF-8，保留内嵌 NUL |
| `json_field_int` | `int` | 有符号 64 位范围内的整数字面量，不含小数点或指数 |
| `json_field_float` | `float` | 整数、小数及科学计数法，转换为 binary64 |
| `json_field_bool` | `bool` | `true` 或 `false` |
| `json_field_object` | `str` | 从左花括号到配对右花括号的原文，保留内部空白及转义，可递归读取 |
| `json_field_array` | `str` | 从左方括号到配对右方括号的原文，保留内部空白及转义 |
| `json_field_scalar` | `JsonScalar` | 字符串、布尔值、数字或 `null` |

## 标量比较

`json_scalar(&text)?` 读取一个完整的 JSON 标量。`json_field_scalar(&text, &key)?` 在验证根对象后读取一个顶层标量。两者返回独立的 `JsonScalar`。用 `equals` 比较类型和值，可把筛选条件解析一次，用于多行记录。

```coffee
from std.json import json_scalar, json_field_scalar

def matches(line: &str) -> bool raises Error:
    let want = json_scalar("-1.5")?
    let actual = json_field_scalar(line, "price")?
    return want.equals(&actual)
```

数字按十进制有效位与指数比较，`-150e-2` 等于 `-1.50`，`-0` 等于 `0`，无需先舍入到浮点。字符串按解码后的字节比较。数字 `1`、字符串 `"1"` 和布尔值 `true` 互不相等。数组和对象触发 `JsonCode.Type`。需要原始数字文本时请保留输入，`JsonScalar.value` 存储的是用于比较的内部表示。

## 数组

```coffee
from std.json import json_array

def sum_array(text: str) -> int raises Error:
    let items = json_array(&text, -1)?
    let total = 0
    for i in 0..items.count:
        total += items.item_int(i)?
    return total
```

`json_array(text: &str, size: int) -> JsonArray raises Error` 读取完整的根数组。负数表示不限长度，非负数要求精确匹配。空数组的 `count` 为 0。扫描时只记录直接元素的起止字节，返回值拥有独立文本和索引。输入长度为 N、元素数为 M 时，建索引耗时 O(N)，存储开销为文本副本和 O(M) 个偏移。访问一个元素无需再次扫描前面的元素。

下标从 0 开始。`item_str(i)`、`item_int(i)`、`item_float(i)`、`item_bool(i)`、`item_object(i)`、`item_array(i)` 与同名后缀的字段读取器使用相同的返回类型、转义和数值规则。它们会复用解析器的工作区，均声明 `mut self` 和 `raises Error`。可重复或乱序读取，字符串和容器原文可独立于数组存活。

## 按模型解码

```coffee
from std.json import Json as Codec

class Tree<T>:
    value: T
    children: buf<Tree<T>>

def read_tree(text: str) -> Tree<str> raises Error:
    return Codec.parse<Tree<str>>(text)?
```

`{"value":"leaf","children":[]}` 表示叶节点。每个递归环必须经过可为空的 `buf<T>`。缺少 `children` 会报 `Missing`，传入 `null` 会报 `Type`。必填对象和非空定长数组构成的环无法终止，驱动会拒绝生成。泛型参数必须具体，展开不能无限增长。

字段和数组元素支持 `i8`、`u8`、`i16`、`u16`、`i32`、`u32`。解码器先用 `int` 读取并检查范围，越界时报告 `JsonCode.Range` 和字段名或下标。

数组既可作为字段，也可作为根。`Codec.parse<buf<Tree<str>>>(text)?` 读取多棵树。`Codec.parse<[int; 4096]>(text)?` 要求恰好 4096 个整数。定长数组长度须为正十进制整数字面量，长度和存储字节数须能用有符号 64 位整数表示。自动解码不返回借用切片 `[T]`。

`[[str; 2]; 3]`、`buf<[str; 2]>` 和 `[buf<str>; 3]` 均可解码。各层分别检查长度，长度不匹配报 `Type`。元素读取失败会释放已构造的资源并传播原始错误。定长结果直接接管填满的缓冲区，无需额外复制元素。模型中不能包含定义了 `__drop__` 的类。

只调用 `Json.parse<T>` 时导入 `Json` 即可，驱动从定义该类的模块解析读取器。直接调用字段或数组函数时需另行导入，如 `from std.json import json_field_array, json_array`。

## 校验和错误

每次查询扫描完整的根对象，只匹配第一层解码后与键逐字节相等的名称。区分大小写，不做 Unicode 规范化。支持 JSON 的所有标准转义、UTF-16 代理对和原始 UTF-8。拒绝非法码点、过长编码、未转义控制字符及孤立代理项。只接受空格、制表、回车和换行作为空白。

数组、对象及 `null` 均参与语法校验。`json_scalar` 和 `json_field_scalar` 接受 `null`，其他强类型读取器不接受。未请求字段只检查语法，不检查该字段的数值范围或同名冲突。每次字段调用独立扫描，读取同一个长度为 N 的对象的 K 个字段需要 O(K × N) 时间。递归读取时错误位置相对于当次传入的容器。

捕获 `Error` 后可用 `err.code` 与 `int(JsonCode.Missing)` 等比较。`err.note` 提供字段名或从 0 开始的字节偏移。

| `JsonCode` | 含义 |
| --- | --- |
| `Syntax` | 字段查询时根不是对象、语法或编码错误、尾随内容 |
| `Missing` | 根对象缺少请求的键 |
| `Type` | 字段或元素类型不匹配、数组读取时根不是数组、数组长度不符 |
| `Range` | 数组下标或整数越界，或非零浮点数舍入后为零或无穷大 |
| `Depth` | 容器嵌套超过 128 层，根对象或数组计为第 1 层 |
| `Duplicate` | 同一请求键在根对象中出现多次，包括转义后同名 |

`src/json_decimal.cf` 只处理已通过语法检查的数字。它用有界整数比值完成二进制舍入，正好处于中点时取偶数，支持次正规数和带符号的零。实现不调用外部数值解析函数。

## 相关测试

| 测试文件 | 覆盖内容 |
| --- | --- |
| `tests/test_json.cf` | 标量和子对象、输入释放、转义、Unicode、含 NUL 的键和值 |
| `tests/test_json_arrays.cf` | 数组字段、空数组、乱序读取、索引扩容、元素类型、范围和嵌套深度 |
| `tests/test_json_errors.cf` | 缺键、类型、重复键、畸形数字、非法编码、逐字节截断、128 与 129 层边界 |
| `tests/test_json_scalars.cf` | 类型区分、解码后的字符串、任意长度十进制指数、缺失与重复字段 |
| `tests/test_json_numbers.cf` | 整数上下界、浮点极值、舍入中点、超长尾数及指数 |

以上用例直接调用标准库函数。`Json.parse<T>` 生成代码的用例见[驱动测试](../../coffee/driver/JSON_DECODE.md#相关测试)。
