# Coffee 语言语法参考

[English](SYNTAX.md)

## 目录

1. [概述](#概述)
2. [词法规则](#词法规则)
3. [类型系统](#类型系统)
4. [语句](#语句)
5. [表达式](#表达式)
6. [控制流](#控制流)
7. [函数](#函数)
8. [类和对象](#类和对象)
9. [枚举](#枚举)
10. [模块导入](#模块导入)
11. [包依赖](#包依赖)
12. [泛型](#泛型)
13. [内存管理](#内存管理)
14. [异常处理](#异常处理)
15. [C 语言互操作性](#c-语言互操作性)
16. [运算符优先级](#运算符优先级)
17. [示例](#示例)

---

## 概述

本页描述当前自举编译器使用的 Coffee 语法。源文件用 `.cf`，C 函数声明文件用 `.cfc`。初次使用可先运行 [README 的完整程序](README.zh-CN.md#第一个程序)。

程序入口写成 `def main() -> int:` 或 `def main() -> void:`。前者返回退出码，后者正常结束时退出码为 0。

普通资源参数默认只读借用。用 `mut x: T` 允许修改，用 `take x: T` 接收所有权。错误声明和处理器可以指定 `Error` 或其子类。

---

## 词法规则

### 标识符

标识符必须以字母或下划线开头，后续可以是字母、数字或下划线。

```
[a-zA-Z_][a-zA-Z0-9_]*
```

**有效标识符示例**:
```
foo, _bar, my_var_123, ClassName, my_function
```

**关键字和保留字**
```
def, class, type, packed, enum, of
if, elif, else, while, for, in, match
let, take, mut, clone, del, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, str, void
```

`take` 和 `mut` 是保留字，不能用作标识符。`c` 在 `c def` 和 `of c` 中有特殊含义，其他位置可以作为名字。

### 注释

```coffee
# 单行注释，持续到行尾
#word 也是注释，井号后不要求空格
let n = 8 // 2  # 整数除法

/* 多行注释
可以跨越多行
*/
```

字符串和字符字面量内的 `#`、`/*` 等按字面读取。

### 字符串字面量

```coffee
"Hello, World!"      # 普通字符串
"Line 1\nLine 2"     # 支持转义字符
f"Hello {name}"      # 格式化字符串
```

---

## 类型系统

### 基础类型

`int(N)+` / `int(N)-` / `float(N)` 中的 **N 是字节数**，不是位数。`int(4)+` 对应 C `int`。

| 类型 | 描述 | 宽度 | 对应 C 类型 |
|------|------|------|-------------|
| `int` | 默认整数类型 | 8 字节（64 位） | `long long` |
| `int(1)+` | 1 字节有符号整数 | 8 位 | `int8_t` / `char` |
| `int(2)+` | 2 字节有符号整数 | 16 位 | `int16_t` / `short` |
| `int(4)+` | 4 字节有符号整数 | 32 位 | `int32_t` / `int` |
| `int(8)+` | 8 字节有符号整数 | 64 位 | `int64_t` / `long long` |
| `int(1)-` | 1 字节无符号整数 | 8 位 | `uint8_t` / `unsigned char` |
| `int(2)-` | 2 字节无符号整数 | 16 位 | `uint16_t` / `unsigned short` |
| `int(4)-` | 4 字节无符号整数 | 32 位 | `uint32_t` / `unsigned int` |
| `int(8)-` | 8 字节无符号整数 | 64 位 | `uint64_t` / `unsigned long long` |
| `float` | 默认浮点类型 | 8 字节（64 位） | `double` |
| `float(4)` | 4 字节浮点数 | 32 位 | `float` |
| `float(8)` | 8 字节浮点数 | 64 位 | `double` |
| `bool` | 布尔类型 | 1 字节 | `_Bool` / `bool` |
| `str` | 字符串类型 | 指针 | `const char*` |
| `void` | 空类型 | - | `void` |

**短名** `i8`、`i16`、`i32`、`i64` 分别表示 1、2、4、8 字节有符号整数，对应的无符号类型是 `u8`、`u16`、`u32`、`u64`。`f32`、`f64` 分别是 `float(4)`、`float(8)`。

在泛型参数末尾，建议写 `buf<u8>`。使用长写法时写 `buf<int(1)- >`，在无符号后缀 `-` 和右尖括号 `>` 之间留空格，避免与 `->` 混淆。`new_buf(int(1)-, n)` 的类型后面是逗号，无需额外空格。表达式里的 `float(4)` 是转换，把值转成 4 字节浮点数写 `f32(x)`。

### 复合类型

#### 数组

```coffee
[T; N]      # 固定大小数组，N 为编译时常量
[T]         # 切片类型（动态大小）
```

**示例**:
```coffee
let arr: [int; 5] = [1, 2, 3, 4, 5]
```

**注意**:
- 切片 `[T]` 是胖指针 `{ ptr, i64 len }`，可用于 Coffee `def` 的参数和返回值；`c def` 仍不能使用 `[T]`
- 数组索引访问使用 `array[index]` 语法
- `for x in …` 可以遍历值元素的数组、切片和 `buf<T>`，也可以遍历同类型元素的元组

#### 元组

```coffee
(T1, T2, T3, ...)      # 任意数量的类型
```

**示例**:
```coffee
let pair: (int, str) = (42, "hello")
let triple: (int, float, bool) = (1, 3.14, True)
```

#### 函数类型

```coffee
def(T1, T2, ...) -> R     # 函数类型，参数列表和返回类型
```

**示例**:
```coffee
let positive: def(int) -> bool = def(n: int) -> bool:
    return n > 0
```

#### 引用类型

```coffee
&T        # 共享引用
&mut T    # 可变引用
```

共享引用 `&T` 始终只读，形参和局部绑定遵循相同规则。详见[参数与借用](#参数与借用)。

#### 泛型应用

```coffee
List<T>              # 类型参数（类/函数头上的名字）
List<int>            # 用 int 作为类型参数
List<List<int>>      # 嵌套类型参数
```

函数类型参数可用 `T: 接口名` 约束。见 [泛型](#泛型)。

---

## 语句

### 变量声明

函数内，给尚未绑定的简单名字首次赋值会在当前块声明局部变量，类型由右侧推断。已有绑定会被更新。字段、下标和 `+=` 等复合赋值不能声明变量。

```coffee
count = 1
count = count + 1
let small: i32 = 42
```

`let` 用于显式声明，可以附带类型标注。更新已有变量时直接赋值。
```coffee
let x: int = 42
let y: float = 3.14
let name: str = "Coffee"
let enabled: bool = True
```

**类型推断**：省略类型标注时，类型取自右边的值。

```coffee
let n = 42                 # int
let ratio = 1.5            # float
let name = "Coffee"        # str
let p = P(x=1)             # P
let total = n + 8          # int
```

数字字面量默认推断为 `int` 或 `float`（8 字节）。需要窄类型时写标注。空数组 `[]` 需要类型信息，返回 `void` 的调用不能用来初始化变量。

默认整数范围是 −2⁶³ 到 2⁶³−1。声明为 `u64` 时可写到 2⁶⁴−1，超出范围的字面量在编译时拒绝。二进制、八进制、十进制和十六进制遵循相同的范围检查。

```coffee
let minimum: int = -9223372036854775808
let high: u64 = 0x89abcdef81234566
let maximum: u64 = 18446744073709551615
```

### 模块级 `let`

函数外的 `let` 是全局变量，在 `main` 开头按书写顺序求值：

```coffee
let limit = 10
let greeting: str = "hi"
let table: [int; 3] = [1, 2, 3]
let origin: Point = Point(x=0, y=0)
```

全局变量归程序所有。可以读取字段、借用、修改元素或整体重新赋值。赋新值时会释放旧资源。`take` 不能用于全局变量。不能用 `del`、传给 `take` 形参或直接返回等方式取走全局资源。需要独立副本时可用 `clone greeting`。

### 赋值语句

```coffee
variable = value
```

**示例**:
```coffee
x = 100
name = "Updated"
```

赋值目标还可以是数组元素或可变引用指向的位置：

```coffee
a[i] = v      # 写数组元素
*r = *r + 1   # 通过可变引用写入
```

`*r = v` 要求 `r` 是可变引用。替换 `buf<T>` 中已有的资源元素时，旧元素会被释放。

### 复合赋值

```coffee
t += 2    # t = t + 2
t -= 1
t *= 3
t %= 4
t //= 2   # 整数除；浮点用 /=
```

`t op= v` 就是 `t = t op v`，目标可以是变量、字段或下标。目标表达式可能求值两次，所以不要在下标里放有副作用的调用。

### return 语句

```coffee
return value
return          # 对于 void 函数
```

**示例**:
```coffee
def add(a: int, b: int) -> int:
    return a + b

def say_hello() -> void:
    print("Hello!\n")
    return
```

### break 和 continue

```coffee
break       # 跳出循环
continue    # 继续下一次迭代
```

---

## 表达式

### 字面量

```coffee
42          # 整数字面量
0xFF 0b1010 0o17 1_000   # 十六进制 / 二进制 / 八进制 / 下划线分隔
'a'         # 字符字面量，就是整数 97（支持 '\n' '\t' '\\' '\'' '\0'）
3.14        # 浮点数字面量
True        # 布尔值 True
False       # 布尔值 False
"hello"     # 字符串字面量
```

### 变量引用

```coffee
variable_name
```

### 二元运算符

| 运算符 | 描述 | 优先级（高→低） |
|--------|------|--------|
| `*` `/` `//` `%` | 乘、浮点除、整数除、取模 | 1 |
| `+` `-` | 加、减、字符串拼接 | 2 |
| `<<` `>>` | 左移、右移 | 3 |
| `&` | 位与 | 4 |
| `^` | 位异或 | 5 |
| `\|` | 位或 | 6 |
| `<` `<=` `>` `>=` | 比较 | 7 |
| `==` `!=` | 等于、不等于 | 8 |
| `and` | 逻辑与 | 9 |
| `or` | 逻辑或 | 10 |

位运算优先级高于比较，所以 `x & 1 == 0` 就是 `(x & 1) == 0`。

`and`、`or`、`not` 只接受 `bool`，结果也是 `bool`。`and` 和 `or` 短路求值。`not` 的优先级与 Python 一致，低于所有比较（包括 `==` 和 `!=`），高于 `and`。`and` 又高于 `or`。

```coffee
let x = 1
let y = 2
let ready = True
let paused = False
let ok = not x == y and ready or paused
# 等价于 ((not (x == y)) and ready) or paused
```

整数溢出会回绕。编译器不插入除零检查，使用 `//` 或 `%` 前应确保除数非零。`int` 与 `float` 不能混算，需要显式 `float(x)` 或 `int(x)`。

**注意**: `/` 只用于浮点（两侧都为浮点）；两个整数相除必须写 `//`（向零截断，同 C），`//` 不接受浮点。行注释以 `#` 开头。

**注意**: `+` 用于两个 `str` 时拼接出一个新的 owned `str`，两个操作数只是被借用、不会被移走。

### 一元运算符

```coffee
-x           # 负号
not x        # 逻辑非
~x           # 位非（按位取反）
&x           # 共享借用（变量、字段 p.x、下标 a[i]）
&mut x       # 可变借用
take x       # 显式移动到需要所有权的位置
clone x      # 克隆
*r           # 解引用
```

### 函数调用

```coffee
function_name()
function_name(arg1, arg2)
function_name(arg1, arg2, arg3)
```

### 成员访问

```coffee
object.field
object.method(args)
```

### 数组索引

```coffee
array[index]
array[expression]
s[i]          # str 的字节访问，类型是 int(1)-；越界会终止程序（长度存在字符串前 8 字节，O(1)）
```

### 内建函数

```coffee
len(x)        # str（字节数，可含 NUL）、数组、切片、缓冲区的长度，返回 int
sizeof(T)     # 类型占用的字节数，类名对应实例的存储块大小
panic("无法继续")  # 向标准错误写入字符串并终止程序
```

`len` 和 `sizeof` 是保留的内建名；用户自己定义了同名函数时以用户的为准。在泛型函数和方法中，`sizeof(T)` 按实例化后的具体类型计算。类取实例块大小，元组计入对齐填充。参数须为单个类型名。

### 字符串借用

`text: str` 默认借用字符串，可直接读取字节和长度。下面循环中的三次调用都保留调用方的所有权，程序返回 24。

```coffee
def size(text: str) -> int:
    return len(text)

def main() -> int:
    let text = "Coffee"
    let total = 0
    for index in 0..3:
        total += size(text)
    return total + len(text)
```

显式写成 `text: &str` 时，既可传 `&text`，也可直接传字符串字面量。对具体的 `&str`、`&int`、`&float`、`&bool` 等共享引用形参，若函数不返回引用，类型恰好匹配的局部变量和参数名可以省略 `&`。给 `&User`、`&buf<T>` 等形参传对象时显式写 `&`。普通资源参数的默认借用不受这条省略规则限制。

### 多行语句

圆括号或方括号未闭合，或行尾是二元运算符（`+ - * / // % & | ^ << >> and or == != < > <= >=` 等）时，下一行继续同一条语句。括号内可以夹注释。

```coffee
let total = add(1,
                2) +
            3
```

### 类型转换

```coffee
int(value)       # 转换为整数
float(value)     # 转换为浮点数
bool(value)      # 转换为布尔值
```

### 元组字面量

```coffee
(value1, value2, value3)
(1, "hello", 3.14)
```

### 数组字面量

```coffee
[value1, value2, value3]
[1, 2, 3, 4, 5]
```

### 类实例构造

类实例只用圆括号构造。有字段的类逐个写出 `字段名=表达式`，无字段类使用空圆括号。

```coffee
class Point:
    x: int
    y: int

class Marker:

let point = Point(x=10, y=20)
let marker = Marker()
```

普通类的字段不能按位置传入。命名字段只用于构造实例，普通函数调用按位置传参。`raise Error(...)` 的简写见[构造错误](#构造错误)。

### 格式化字符串

```coffee
f"Hello {name}, you are {age} years old!"
```

`{...}` 里可以写任意表达式（`{n + 1}`、`{p.name}`、`{f(&s)}`、`{-n}`），类型必须是 `str`、整数、浮点或 `bool`，别的类型是 E104。`str` 只是被读取，不会移走；整数按十进制打印，浮点打印成能读回同一个值的最短十进制（`5.0`、`0.1`、`1e+16`、`1.5e-07`、`inf`、`nan`；指数在 -4 到 16 之间用小数点形式）。`{` 后面不是表达式开头（比如空格）时按字面字符处理。`{{` 和 `}}` 是字面的大括号；表达式里可以写字符串字面量（`{name + "!"}`）。

`{表达式:格式}` 的格式是 `[[填充]对齐][0][宽度][.小数位][类型]`。对齐可选 `<`、`>`、`^`，填充是 ` 0-*_.#=+|~x` 之一。整数进制可选 `x`、`X`、`b`、`o`，浮点可用 `f`。例如 `{n:5}`、`{s:*^9}`、`{n:08b}`、`{x:.2}`、`{x:8.3f}`。

数字默认靠右，`str` 和 `bool` 默认靠左。数字格式中的 `0` 在符号后补零。`.N`（0 到 30）对精确十进制展开按最近偶数舍入。`str` 和 `bool` 不能带类型、小数位或补零标记，整数不能带小数位和 `f`，浮点不能带进制类型，否则报 E104。数字转换由 `coffee/rt/src/fmt.cf` 实现，编译器按需加入程序。

---

## 控制流

### 编译期选择

```coffee
when target.os == "windows":
    from win_io import read
elif target.os == "linux":
    from posix_io import read

def batch_size() -> int:
    when build.test or build.feature("small"):
        return 4
    else:
        return 256
```

`when` 条件写在一行，用缩进组织分支，可在模块或语句中嵌套。只解析首个匹配分支的依赖、声明和语句。所有分支都要满足词法与条件表达式规则，导入限模块作用域，选择后的函数体必须有效。

支持布尔字面量、括号、`and`、`or`、`not`、`==` 和 `!=`。用双引号字符串比较 `target.os`、`target.arch`、`target.abi`、`target.format`、`target.endian`、`host.os` 和 `host.arch`，用整数比较 `target.pointer_bits`。host 是运行编译器的环境，target 是程序运行的环境。用 `-g`、`--test` 和 `--features=small,trace` 设置 `build.debug`、`build.test` 和 `build.feature("small")`。条件不执行任意函数，也不读取环境变量。

### if 语句

```coffee
if condition:
    body

if condition:
    body
else:
    else_body

if condition:
    body
elif condition2:
    elif_body
else:
    else_body
```

**示例**:
```coffee
if x > 0:
    printf("x is positive\n")
elif x < 0:
    printf("x is negative\n")
else:
    printf("x is zero\n")
```

### while 循环

```coffee
while condition:
    body
```

**示例**:
```coffee
let i: int = 0
while i < 10:
    printf("i = %d\n", i)
    i = i + 1
```

### for 循环

```coffee
for variable in collection:
    body

for variable in range(start, end):
    body

for variable in start..end:
    body
```

**示例**:
```coffee
for i in 0..10:
    printf("i = %d\n", i)

for item in items:
    printf("item = %s\n", item)
```

`0..n` 是左闭右开的整数范围，不含 `n`。也可以用 `range(start, end)`，或遍历值元素的数组、切片、`buf<T>` 和同类型元素的元组。

### match 语句

```coffee
match value:
    pattern1 -> result1
    pattern2 -> result2
    _ -> default_result
```

**示例**:
```coffee
def describe(x: int) -> str:
    match x:
        0 -> "zero"
        1 -> "one"
        _ -> "other"
```

分支可以是多语句块：`->` 后面换行，下面写更深一层缩进的语句。

```coffee
match e:
    E.A -> return 0
    E.B(n) ->
        let m = n + 1
        return m * 2
```

或模式：`A | B -> ...`。可以绑定名字，但每个分支必须绑定同一组名字，类型也要相同，否则是错误；绑定的资源（如 `str` 载荷）在任一分支下都归这条 arm 所有。穷尽性检查把每个分支都算上。

```coffee
match e:
    E.A(n) | E.B(n) -> return n
    _ -> return 0
```

`match` 只计算一次匹配对象，只执行选中的分支。每个分支提供一个类型一致的表达式，模式必须穷尽，仅有守卫不算覆盖。

整个初始值、赋值右侧、返回值或分支结果可使用缩进写法。在调用参数、运算、下标等表达式中，用圆括号包住冒号后的分支，允许尾逗号。异步函数也可使用两种写法，`await` 仍须独立成句。

```coffee
def score(ready: bool, count: int) -> int:
    return match ready:
        True -> 10 + match count: (0 -> 0, _ -> 2)
        False -> 0

def best(ready: bool) -> int:
    return score(ready, match ready: (True -> 1, _ -> 0))
```

结果需要有具体类型，不能是 `void`、借用视图或 `object`。先将拥有所有权的结果绑定到局部变量再借用。不能直接移出资源字段或下标元素，可复制的字段可以显式 `clone`。[嵌套匹配](coffee/ir/tests/test_match_expr_lifetime_run.cf)求值期间，外层实参的借用仍然有效。

独立的 `match` 是语句。当它是**非 void 函数（或方法）的最后一条语句**时，写成裸表达式的分支值就是返回值（等价于 `return <表达式>`）。其它位置的 `match` 分支值会被丢弃。

非 `void` 函数的每条可达路径都要返回值、抛错或终止，否则报 `missing return`。方法还可以用末尾表达式返回值。直接调用 `panic("消息")` 和没有 `break` 的 `while True:` 都会阻止控制流落到函数末尾。

---

## 函数

### 异步函数

```coffee
from std.tasks import Task, delay

async def later(mut task: Task) -> int:
    let value: int = task.value
    await delay(10)
    return value + 1
```

静态应用可让有已验证所有权布局的[库资源](docs/reference/async.zh-CN.md#挂起时保留库资源)跨 `await`。请在任务之前导入类和返回该类的库函数，两者均支持 `as` 别名。取消时清理任务仍持有的所有者。

顶层 `async def` 接收一个可修改的任务参数，返回整数。`await` 是独立语句，可用于嵌套条件、`while`、整数范围循环和不绑定名字的 `match` 分支。`try` 主体可在挂起后恢复，仍使用原处理器。`except` 处理器的首次 `await` 必须是直接语句。挂起前保存所需字段，挂起后不能再使用原错误绑定。编译器生成可恢复函数，交给 `Scheduler.spawn` 调度，直接调用只运行一段。任务帧可保存已初始化的 `int`、`bool` 和拥有所有权的 `str` 局部变量。计算得到的初始值须标注类型。先声明字段类型，再声明类和任务。普通类无需自定义 `__drop__` 即可跨挂起点存活。支持[混合嵌套](library/std/tests/test_async_container_shapes.cf)的定长数组与缓冲区，例如 `buf<buf<Ticket>>` 和 `[buf<Ticket>; 2]`。直接构造、可证明的工厂返回值以及每个分支都构造同一个类的 `match` 都可作为来源。[泛型所有者](library/std/tests/test_async_generic_owner.cf)保留具体布局。

可写 `let view = &box` 或 `let count = &mut box.n`。恢复所有者之后会重建[只读与可变引用](library/std/tests/test_async_places.cf)。固定字段路径、引用别名和 `&*view` 可跨等待。`&mut box.items[index()]` 中的[下标](library/std/tests/test_async_index.cf)只在建立借用时求值一次。若编译器能证明返回值沿固定路径指向首个参数或 `self`，则[调用返回的引用](library/std/tests/test_async_projection.cf)也可跨等待。恢复时复用保存的下标或已证明的路径，不会重复调用。切片和返回路径由分支决定的借用不在支持范围内。参见[等待与取消](docs/reference/async.zh-CN.md)。

两次直接等待之间及[含挂起点的分支和循环](library/std/tests/test_async_owner_resume.cf)中，可以用同类构造器或未被遮蔽的直接工厂替换资源类实例。未执行赋值的路径保留原值。赋值时释放旧值，下次挂起时只保存新值。

[多维定长数组](library/std/tests/test_async_nested_frames.cf)可以跨挂起点保存，外层可包一层缓冲区，例如 `buf<[Ticket; 2]>`。

### 安全缓冲区 `buf<T>`

`buf<T>` 是带长度、自动清零、作用域结束自动释放的缓冲区，语言层面不是裸指针；编译后只剩 `{ptr, len}` 一对值和指针算术，检查是内联的比较。元素 `T` 可以是 `int`、`float`、`bool` 等值类型，也可以是 `str` 或类。资源元素会在释放缓冲区前逐个释放。

```coffee
let b: buf<int> = new_buf(int, 16)   # 16 个元素，全部为 0
b[3] = 7                             # 越界会终止程序
let n = len(b)                       # 元素个数
b = buf_resize(b, 32)                # 复制保留的元素，新增部分清零，赋值时释放原缓冲区
memset(buf_ptr(b), 0, 8)             # buf_ptr 显式取出 object 交给 C，调用期间 b 必须还活着
```

`buf<T>` 拥有存储块。`let c = b` 在最后一次使用时转移所有权，普通参数 `b: buf<T>` 只借用。写元素用 `mut b: buf<T>`，接管缓冲区用 `take b: buf<T>`。字段里的缓冲区随所属对象一起释放。裸 `buf` 是 C 边界上的拥有型指针，例如 `let p: buf = malloc(n)`。

`buf_ptr` 接受缓冲区或其描述符的借用，返回数据区的起始地址，所有权保持不变。C 调用期间要保持存储有效，传入只读借用时 C 端也必须只读。

`&buf<T>` 允许读下标和长度，也可传给 `[T]` 参数。要通过引用写元素，使用 `&mut buf<T>`。切片 `b[lo..hi]`、`b[lo..]`、`b[..hi]` 是只读视图，越界会终止程序。子切片目前只能直接用在实参、`len(...)` 等位置，不能保存为 `let s = b[1..3]`。

`clone samples` 会创建独立的 `buf<T>`，并递归复制其拥有的元素。克隆允许复制的类时，其中的缓冲区字段和资源元素会独立复制。`buf_resize` 保留原缓冲区并复制元素，元素自身或其拥有的字段带有析构方法时会报 E104。

已知长度的缓冲区可以直接转为定长数组，交出原来的存储。元素类型必须相同，不能带自定义析构器。请先初始化所有元素。实际长度与正整数 N 不符时会触发边界检查，转换成功后不能再使用原变量。

```coffee
def pair() -> [int; 2]:
    values = new_buf(int, 2)
    values[0] = 20
    values[1] = 22
    return (take values) as [int; 2]
```

### 指针与整数

整数不会隐式变成指针，指针也不会隐式变成整数：`let n: int = malloc(8)` 和 `free(n)` 都是类型错误，要写 `malloc(8) as int`、`n as object`。字面量 `0` 是唯一能直接当 `object` 的整数（空指针）。`object` 可用作裸 `buf`，这会把释放责任交给 Coffee。把 C 字符串复制成 Coffee 字符串要写 `p as str`。

### 其他限制（目前）

- 同一作用域重复定义函数是 E201。缩进必须回到某个已有层级。多分支条件使用 `elif`。
- 元组下标 `t.0` 不支持（报错会明说），请用带命名字段的类。
- 支持函数值。嵌套函数和匿名函数不能捕获外层局部变量。继承没有动态分派。

### 函数定义

```coffee
def function_name(param1: type1, param2: type2) -> return_type:
    body

def id<T>(take x: T) -> T:
    return x
```

**示例**:
```coffee
def add(a: int, b: int) -> int:
    return a + b

def greet(name: str) -> str:
    return f"Hello, {name}!"
```

省略返回类型时默认为 `void`，例如 `def inc(mut x: int):`。要声明可传播的错误，须在返回类型后写 `raises E`，包括 `-> void raises E`。

### 参数与借用

以类 `User` 为例，函数签名决定了调用期间的权限和调用后的所有权。

| 形参 | 调用 | 函数体内 | 调用后 |
| --- | --- | --- | --- |
| `u: User` | `show(u)` | 只读借用，可读字段、调用只读方法 | 调用方仍拥有 `u` |
| `mut u: User` | `rename(u, name)` | 可写字段、调用可变方法 | 调用方拥有修改后的 `u` |
| `take u: User` | `save(u)` | 接管资源，可保存、返回或释放 | 原变量失效，重新赋值后才能再读 |

```coffee
class User:
    name: str

    def change(mut self, name: str):
        self.name = clone name

def show(u: User) -> int:
    return len(u.name)

def rename(mut u: User, name: str):
    u.change(name)

def save(take u: User) -> int:
    return show(u)

def main() -> int:
    u = User(name="Ada")
    n = show(u)
    rename(u, "Coffee")
    let consume: def(take User) -> int = save
    return n + consume(u)
```

上例返回 9。`name` 是借来的字符串，用 `clone name` 给字段一份独立副本。借来的资源不能直接返回、移入字段、传给 `take` 形参或 `del`。函数类型也要保留 `take` 标记。若一次调用同时只读借用和可变借用同一对象，例如把 `u` 同时传给 `(a: User, mut b: User)`，会报 E401。

#### 可变参数与底层引用

```coffee
def inc(mut x: int):
    x += 1

def reset(x: &mut int):
    *x = 0

def main() -> int:
    value = 9
    reset(&mut value)
    inc(value)
    inc(&mut value)
    return value
```

上例返回 2。`mut x: T` 可以直接修改标量、类的字段和缓冲区的元素。可以直接传可写位置，如 `inc(value)`、`inc(v.n)`，也可以显式借用 `&mut value` 或传入已有可变引用。临时值和全局变量不能直接作可变借用目标。

显式可变引用写作 `x: &mut T`。通过 `*x` 读写标量，直接用 `x.field` 或 `x[i]` 访问聚合内容。不能通过 `*x = value` 整体替换类实例。不要在参数名前的 `mut` 或 `take` 上叠加引用类型。

`&T` 只允许读取和调用只读方法。通过共享引用不能写字段或缓冲区元素、调用 `mut self` 方法，也不能把它转交给要求可写借用的参数。这些限制同样适用于嵌套字段。

#### 重新绑定字符串

`mut s: str` 允许用赋值或 `+=` 更新调用方的字符串。显式引用 `r: &mut str` 用 `*r = ...` 重新绑定。两者都不能按下标写字节。调用方保留所有权，借用期间不能取走或释放该字符串。

```coffee
def greet_user(mut s: str):
    s = "Hello, " + s
    s += "!"

def clear_text(r: &mut str):
    *r = ""

def main() -> int:
    let name = "Ada"
    greet_user(name)
    print(name)
    clear_text(&mut name)
    return len(name)
```

用 `--have-c` 导出标量可变参数时，C 头文件使用指针类型。例如 `c def bump(mut n: int) -> void` 对应 `void bump(long long* n)`。

### C ABI 函数

```coffee
c def function_name(param1: type1, param2: type2) -> return_type:
    body
```

C ABI 函数可以被 C 代码调用。

**示例**:
```coffee
c def coffee_add(a: int, b: int) -> int:
    return a + b
```

### 函数级错误处理

`@catch(handler)` 独占一行，紧贴在被标注函数的定义前，与 `def` 同级缩进。处理函数接收一个错误参数，并返回与被标注函数相同的类型。局部 `try` 优先。完整示例见[异常处理](#异常处理)。

### 匿名函数

```coffee
let callback: def(int) -> int = def(x: int) -> int:
    return x * 2
let result = callback(3)
```

函数类型只写参数类型，匿名函数的形参要有名字。向 C 传递回调时，先用 `let` 绑定函数值，再把变量作为实参。

### 主函数入口

```coffee
def main() -> int:
    return 0
```

---

## 类和对象

### 类定义

```coffee
class ClassName:
    field1: type1
    field2: type2

    def method(self, param: type) -> return_type:
        body

class List<T>:
    len: int
```

**示例**:
```coffee
class Point:
    x: int
    y: int

    def new(x: int, y: int) -> Point:
        return Point(x=x, y=y)

    def get_x(self) -> int:
        return self.x

    def set_x(mut self, x: int) -> void:
        self.x = x
```

### 继承

```coffee
class DerivedClass of ParentClass:
    field: type
```

**示例**:
```coffee
class Animal:
    name: str

    def speak(self) -> str:
        return "Some sound"

class Dog of Animal:
    breed: str

    def speak(self) -> str:
        return "Woof!"
```

### 紧凑类（位字段）

解析器接受下面的写法。自举后端没有提供位字段紧凑布局保证，不要据此推算内存大小或 C 结构体布局。

```coffee
packed class DataStruct:
    field1: type1:1    # 1 位字段
    field2: type2:7    # 7 位字段
```

### 构造函数

`Point(x=1, y=2)` 直接初始化字段。上例的 `new` 没有 `self`，是一个普通静态方法。静态方法和实例方法都用 `.` 调用，例如 `Point.new(1, 2)` 和 `p.get_x()`。

### 方法定义

字段和方法允许同名。`p.x` 和 `p.x = n` 访问字段，`p.x()` 调用方法。两者各自按接收者的静态类型沿继承链查找。若同名字段存的是函数，先用 `f = p.x` 取出，再调用 `f()`。

`self` 默认只读。写字段或调用会修改自身的方法必须声明 `mut self`。调用方法时无需额外标记。

```coffee
def main() -> int:
    p = Point.new(1, 2)
    p.set_x(42)
    return p.get_x()
```

---

## 枚举

### 枚举定义

```coffee
enum EnumName:
    Variant1
    Variant2
    Variant3(field_type)
    Variant4(field1: type1, field2: type2)
```

**示例**:
```coffee
enum Color:
    Red
    Green
    Blue
    Rgb(r: int, g: int, b: int)
```

### 枚举值与模式

枚举变体和静态方法都可用点号访问，例如 `Color.Red`、`Point.new(0, 0)`。

```coffee
let color: Color = Color.Red

match color:
    Color.Red -> ...
    Color.Rgb(r, g, b) -> ...
    _ -> ...
```

### 枚举变体字段

枚举变体可以包含字段：

```coffee
# 无字段变体（单元变体）
Red

# 单字段变体（元组风格）
Green(int)

# 多字段变体（命名风格）
Rgb(r: int, g: int, b: int)
```

---

## 模块导入

### 导入 Coffee 模块

在文件顶层选择导入的名字，函数和类可以写在同一个列表中，每个名字可单独指定别名。导入只绑定到当前文件。

```coffee
from std.fs import File
from std.json import Json, json_field_str as field
from std import println as line, eprintln
from std.numbers import *
import std.strings as strings
```

- `from app.tools import f, g as other` 查找 `app/tools.cf`，在当前文件中使用 `f` 和 `other`。
- `from std.numbers import *` 开放导入该模块的名字，可以直接调用 `format_int(42)`。多个模块有同名声明时，用按名导入或模块别名消除冲突。
- `import std.strings as strings` 绑定模块别名，通过 `strings.trim(&text)` 访问模块中的声明。

导入写在一行内，不使用相对点号、括号列表或尾逗号。直接调用未绑定的 `print("hello")` 会按需加载标准库，`println` 等其他函数要显式导入。查找路径见[包依赖](#包依赖)。

### 导入 C 函数

```coffee
from libc import function_name of c
from libm import function1, function2 of c
```

**示例**:
```coffee
from libc import printf, fprintf, exit of c
from libm import sin, cos, sqrt of c
from mylib import my_function of c
```

libc 和 libm 的签名已内置。其他库的 `.cfc` 声明放在源文件旁、`lib/` 或 `-I` 指定的目录中。项目可在 [Tea 原生依赖表](coffee/tea/NATIVE_DEPS.md)中绑定静态库。也可用 `coffee2 -c header.h` 从头文件生成声明，再检查结果。详见[链接 C 库](docs/how-to/link-a-c-library.md)。

C 导入写在模块顶层。`of c` 只允许跟在显式符号列表之后，不能使用通配符或点分库名。每个符号都能指定别名，例如 `from libc import write as output, strlen of c`。别名仅影响当前文件中的调用，链接时仍使用原始符号。

---

## 包依赖

`std` 和 `std.*` 优先使用 `-I` 指定的标准库，再尝试当前目录下的 `library/std/src`。在仓库外可传 `-I <仓库>/library/std/src` 或 `-I <仓库>/library`。其他依赖也需放在本地。用 `tea` 构建时，在 `coffee.toml` 的 `[build]` 中设置 `include`，测试还可以添加 `[test] include`。可用 `tea init` 创建清单，`tea lock` 记录本地依赖，`tea build --locked` 在编译前检查锁。详见 [Tea 参考](docs/reference/tea.zh-CN.md)。

在仓库根目录用 `coffee2 example.cf -I library/std/src -o example` 编译下面的示例。程序返回 42。

```coffee
from std.mem import IntBuf

def main() -> int:
    values = IntBuf.new()
    for i in 0..20:
        values.push(i + 1)
    let saved = take values
    return saved.get(1) + saved.get(19) + saved.length()
```

`IntBuf.push` 自动扩容，`get` 越界返回 0。`clone values` 会复制缓冲区，`take values` 会转移所有权。用 `length()` 获取实际元素个数。

---

## 泛型

自举编译器按具体类型参数实例化泛型函数和方法。

```coffee
class Box<T>:
    value: T

def id<T>(take x: T) -> T:
    return x

def main() -> int:
    let box: Box<int> = Box(value=1)
    return id(box.value)
```

可以嵌套使用类型参数，如 `Box<Box<int>>`。普通泛型函数由实参推断类型。上例的 `id` 要把参数原样返回，故声明 `take x: T`，也能接收并返回字符串等资源。

### 按类型解码 JSON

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

def main() -> int:
    try:
        cfg = load("{\"server\":{\"host\":\"localhost\",\"port\":42},\"enabled\":true}")
        return cfg.server.port
    except Error as err:
        return 1
```

程序返回 42。`Json.parse<Config>(text)` 由 `coffee2` 驱动生成解码函数。显式类型实参只有一个，`<` 紧跟方法名，`>` 紧接后面的 `(`。文本实参只求值一次。解码按字段声明顺序读取，失败时传递读取器的 `Error`。

根类型可以是有字段的顶层普通类、具体泛型类、变长数组 `buf<T>` 或定长数组 `[T; N]`。字段和元素还可以是 `str`、`int`、`float`、`bool`、`i8`、`u8`、`i16`、`u16`、`i32` 或 `u32`。窄整数在转换前检查范围，越界时报告 `JsonCode.Range`。定长数组的 N 须为正十进制整数字面量，存储字节数须能用有符号 64 位整数表示。解码前检查输入长度，不匹配时返回 `JsonCode.Type`。`[T]` 是借用切片，不能作为解码结果。

```coffee
from std.json import Json

class Node<T>:
    value: T
    children: buf<Node<T>>

def load_nodes(text: str) -> buf<Node<int>> raises Error:
    return Json.parse<buf<Node<int>>>(text)?
```

输入 `[{"value":1,"children":[]}]` 表示一个叶节点。递归环必须经过能以空数组终止的 `buf<T>`。只经过必填对象或非空定长数组的环、不断产生新类型的泛型递归都会被拒绝。输入最多嵌套 128 层容器，根计一层。

解码不支持空类、继承、接口、紧凑类、定义了 `__drop__` 的类，以及引用、枚举、用户类型别名或定宽数值字段。详见 [JSON 解码](coffee/driver/JSON_DECODE.md)和[字段读取规则](library/std/JSON.md)。

### 接口约束

`interface` 声明一组无函数体的实例方法。调用泛型函数时，编译器检查实参类型能否提供这些方法，再按具体类型生成代码。

```coffee
interface Sized:
    def size(self) -> int

class Box:
    n: int
    def size(self) -> int:
        return self.n

def measure<T: Sized>(x: T) -> int:
    return x.size()

def main() -> int:
    let b = Box(n=42)
    return measure(b)
```

上例返回 42。`Box` 不用显式声明实现 `Sized`。接口方法可以声明 `self` 或 `mut self`，实现必须精确匹配接收者模式、参数类型与所有权、返回类型和错误声明。共享引用不能满足可修改接收者的要求，跨模块调用遵循相同规则。约束写在函数的类型参数上，可同时约束多个类型参数。接口仍是泛型约束。只读 `self` 的要求也可以由同名函数字段满足，字段仅接收显式参数，类型、所有权、返回值和错误声明必须匹配。字段类型可以是[泛型参数](coffee/ir/tests/test_interface_callback_param.cf)，按实例化后的函数签名检查。每次调用读取当前字段并间接调用，替换字段后下一次调用即生效。函数字段不能实现 `mut self` 要求。见[回调测试](coffee/ir/tests/test_callback_dispatch.cf)。

---

## 内存管理

整数、浮点数、布尔值和只含值类型的元组、定长数组可以复制。类、`str`、带载荷的枚举、`buf`、`buf<T>` 等资源由所有者负责释放。判断一次操作是否转移所有权，先看目标是否需要拥有这个值。

- **调用函数**时，普通资源形参和 `self` 默认只读借用。`mut` 允许修改，所有权仍在调用方。只有 `take` 形参接管资源。详见[参数与借用](#参数与借用)。
- **初始化、赋值、返回、传给 `take` 形参、构造对象或容器**时，资源变量若在后续所有路径上都不再使用，可以隐式移动。否则报 E302。循环回到下一轮也算一条路径。要保留原值，可对允许复制的类型使用 `clone`。
- 不能直接从字段、下标或解引用的位置搬出资源，例如 `return p.name`、`let x = a[i]`。可借用或写 `return clone p.name`。显式移动后再读报 E300，提前释放后再读报 E301。重新赋值后变量持有新值。
- 作用域退出时自动释放仍持有的资源。数组、元组、类和缓冲区会释放所拥有的元素或字段。引用和切片不释放底层对象。`del` 可提前释放。
- `object` 是 C 句柄，Coffee 不会自动 `free` 它指向的对象。裸 `buf` 拥有可用 `free` 释放的指针，例如 `let p: buf = malloc(n)`。需要专用释放函数的句柄可以封装在带 `__drop__` 的类中。

详见[资源契约用例](coffee/ir/tests/test_resource_contract.cf)和[存储分类](coffee/types/STORAGE.md)。

### 移动操作（转移所有权）

```coffee
let source = "Coffee"
let target = take source
```

`take source` 显式把所有权移给 `target`。可用在初始化、传给 `take` 形参、返回等接收所有权的位置。操作数必须是可转移的局部变量或拥有值的参数名，不能是借来的资源、引用、字段、下标、解引用、临时值或全局变量。借用尚未结束时也不能移动。

标量通常会复制，但 `let b = take a` 即使在 `a` 是整数时也会使它失效。重新赋值前再读 `a` 报 E300。

### 克隆操作（创建副本）

```coffee
let source = "Coffee"
let backup = clone source
let target = take source
```

克隆后仍可使用 `source`。把它移动给 `target` 后，`backup` 仍保留独立副本。

对允许克隆的类，`clone` 深复制嵌套的字符串、类、资源数组、元组和带类型的缓冲区字段。`object`、引用、切片只复制句柄或视图。元素允许克隆时，可直接克隆 `buf<T>`。裸 `buf` 没有元素个数，不能克隆它或拥有它的聚合值。定义了 `__drop__` 的类及直接或间接拥有这类资源的聚合值都禁止 `clone`（E104）。

`match` 读取被匹配的值。模式中绑定的资源（例如 `E.S(s)` 的字符串）是分支拥有的副本，可在分支内移动或在退出分支时释放。绑定禁止复制的资源会报 E104。无需读取时用 `_`，不会产生副本。泛型函数在具体类型确定后也检查这些限制。

### 删除操作

```coffee
del variable
del var1, var2, var3
```

`del` 提前释放仍持有的值。被借用的变量不能 `del`。资源移入类、元组或数组字面量后，原变量已经失去所有权，再执行 `del` 会报 E300。需要保留原变量时，在构造容器时显式写 `clone`。

### 自动清理与 `with`

普通类和泛型类可定义非泛型方法 `def __drop__(self) -> void:`。除接收者外没有参数，返回 `void`，不能声明 `raises`。编译器在释放实例时自动调用它，禁止手动调用。用 `del` 提前释放普通局部资源后，离开作用域时不会再次释放。

```coffee
let log = 0

class Guard:
    n: int

    def __drop__(self) -> void:
        log = log * 10 + self.n

def run():
    outer = Guard(n=1)
    with Guard(n=2) as inner:
        return

def main() -> int:
    run()
    return log
```

上例先清理 `inner`，再清理 `outer`，返回 21。`with 表达式 as 名字:` 将资源绑定在块内。正常离开、提前返回或错误传播都会清理已取得的资源。绑定的资源可以借用，不能转移、直接返回、交给 `take` 形参、重新绑定或提前 `del`。可以返回独立的读取结果。

```coffee
from std.fs import File

def read_text(path: str) -> str raises Error:
    with File.open(path)? as file:
        return file.read()?
```

`File.open` 打开只读文件。`read` 从当前偏移读到文件末尾，再读得到空串。`File.__drop__` 负责关闭描述符。`read_text` 返回的字符串由调用方拥有。

### 借用

```coffee
let x = 1
let y: &int = &x
let before = *y
let z: &mut int = &mut x
*z = before + 1
```

借用位置可以是变量、字段 `p.x`、下标 `a[i]`。编译器还会分析已知函数和方法返回的引用可能来自哪些输入，检查转发和重新赋值后的别名。详见[所有权规则](coffee/own/RULES.md)。

- 同一位置可以同时有多个共享借用，或只有一个可变借用。
- 借用期间不能通过原变量给被借用的位置赋值，也不能 `take` 或 `del`。
- 可变借用期间不能把该地点当普通值使用。
- 不得返回局部变量或按值参数自身的地址。可以返回从引用参数取得的引用。
- 借用持续到持有它的引用最后一次使用。未保存的借用在语句结束时失效。

---

## 异常处理

### 声明、传播与局部处理

`raises E` 声明一种错误类型。`E` 必须是内建 `Error` 或继承自它的类，名字以 `Error` 结尾没有特殊作用。声明和处理器只接受指定类型及其子类。对 `raise` 检查抛出值的静态类型，对调用检查被调函数的 `raises` 声明。

```coffee
class IOError of Error:
class Missing of IOError:

def load() -> int raises Missing:
    raise Missing(42, "找不到文件")

def relay() -> int raises IOError:
    return load()?

def main() -> int:
    try:
        return relay()
    except IOError as err:
        return err.code
```

程序返回 42。`Missing` 可以通过 `raises IOError` 向外传播。`relay` 已声明可能产生任何 `IOError`，调用方可用 `except IOError` 或 `except Error`，只写 `except Missing` 会报 E113。

- 在声明了 `raises E` 的函数中，用 `f()?` 传播调用失败。成功时表达式就是普通返回值。直接 `raise` 不需要 `?`。
- 每个 `try` 只有一个 `except E as err`。失败时先清理离开的作用域，再进入最近的处理块。块内调用可省略 `?`，写上也不会跳过当前处理器。处理块中可以用 `raise err` 重新抛给外层。
- **只检查最近的处理器**。内层 `except` 的类型不兼容时，即使外层有 `except Error`、函数级 `@catch` 或更宽的 `raises`，仍报 E113。没有合适的处理或传播声明也报 E113。
- 对不声明错误的调用使用 `?`，或给顶层 `main`、`c def`、带 `@catch` 的函数加 `raises`，会报 E114。`main` 必须处理被调函数声明的错误。它自身直接执行未捕获的 `raise` 时会报告错误并以状态 1 退出。
- `panic(message)` 接受一个字符串，写入标准错误后终止程序。`except` 和 `@catch` 不能恢复 `panic`。

### 构造错误

内建 `Error` 有 `code: int`、`note: str`、`e: object` 三个字段。可以用 `err.message` 读取 `err.note` 的内容。若子类另行声明了 `message` 字段，该字段有自己的值。

| 直接抛出的写法 | `code` | `message` |
| --- | --- | --- |
| `raise Error(42)` | 42 | 空字符串 |
| `raise Error("磁盘错误")` | -1 | 磁盘错误 |
| `raise Error(42, "磁盘错误")` | 42 | 磁盘错误 |

以上写法将 `e` 设为空指针，也适用于继承链中未增加字段的错误子类。`raise Error()` 无效。子类自身或其父类增加了字段时，用命名字段构造，填入基类字段和附加数据。

```coffee
class ParseError of Error:
    offset: int

def fail() -> int raises ParseError:
    raise ParseError(code=1, note="格式错误", e=0, offset=42)
```

### 函数级恢复

`@catch(handler)` 处理当前函数中没有被局部 `try` 接管的错误。处理函数必须是另一个非泛型函数，只接收一个普通错误参数，不加 `mut` 或 `take`，不能声明 `raises`。返回类型须和被标注函数完全相同。

```coffee
class InputError of Error:

def fallback(err: InputError) -> int:
    return err.code

@catch(fallback)
def divide(a: int, b: int) -> int:
    if b == 0:
        raise InputError(42, "除数为零")
    return a // b

def main() -> int:
    return divide(8, 0)
```

当前函数先清理资源，再调用处理函数。处理函数的返回值就是当前函数的结果，因此 `divide(8, 0)` 返回 42，`divide(8, 2)` 返回 4。处理函数可以用自己的 `@catch` 处理新错误。处理函数直接或间接指回自身会报 E100。更多例子见[处理器测试](coffee/ir/tests/test_catch.cf)和[类型化错误测试](coffee/ir/tests/test_typed_errors.cf)。

### 用枚举表示结果

需要调用方区分成功和失败时，用带载荷的枚举返回结果，在调用处用 `match` 处理。

```coffee
enum ParseResult:
    Ok(v: int)
    Bad(pos: int)

def parse_digit(c: int, pos: int) -> ParseResult:
    if c >= 48 and c <= 57:
        return ParseResult.Ok(c - 48)
    return ParseResult.Bad(pos)
```

---

## C 语言互操作性

### .cfc 文件（C 函数声明）

.cfc 文件用于描述 C 函数签名：

```coffee
# libc.cfc
c def printf(format: str, args: object) -> int(4)+:
c def puts(s: str) -> int(4)+:
c def exit(status: int) -> void:
```

### C 函数导入

```coffee
from libc import printf, fprintf, exit of c
from libm import sin, cos of c
```

### C 函数类型映射

| Coffee 类型 | C 类型 |
|------------|--------|
| `int(8)+` | `long long` |
| `int(4)+` | `int` |
| `int(2)+` | `short` |
| `int(1)+` | `char` |
| `int(8)-` | `unsigned long long` |
| `int(4)-` | `unsigned int` |
| `int(2)-` | `unsigned short` |
| `int(1)-` | `unsigned char` |
| `float(8)` | `double` |
| `float(4)` | `float` |
| `bool` | `_Bool` |
| `str` | `const char*` |
| `void` | `void` |

### Coffee 函数导出到 C

```coffee
c def coffee_function(param: type) -> return_type:
    body
```

---

## 运算符优先级

从高到低：

1. 函数调用、成员访问、下标：`()` `.` `[]`（可任意串联：`a[1].x`、`c.me().get()`、`mk()[2]`）
2. 高优先级一元运算符 `~`、`-`、`&`、`&mut`、`*`、`take`、`clone`
3. 乘除取模: `*`, `/`, `//`, `%`
4. 加减: `+`, `-`
5. 移位: `<<`, `>>`
6. 位与: `&`
7. 位异或: `^`
8. 位或: `|`
9. 比较: `<`, `<=`, `>`, `>=`
10. 相等: `==`, `!=`
11. 逻辑非 `not`
12. 逻辑与 `and`
13. 逻辑或 `or`

赋值 `=` 是语句。

---

## 示例

### Hello World

```coffee
def main() -> int:
    print("Hello, World!\n")
    return 0
```

### 类和方法调用

```coffee
from libc import printf of c
from libm import sqrt of c

class Point:
    x: int
    y: int

    def new(x: int, y: int) -> Point:
        return Point(x=x, y=y)

    def distance_to(self, other: Point) -> float:
        let dx: float = float(self.x - other.x)
        let dy: float = float(self.y - other.y)
        return sqrt(dx * dx + dy * dy)

def main() -> int:
    p1 = Point.new(0, 0)
    p2 = Point(x=3, y=4)
    let dist: float = p1.distance_to(p2)
    printf("Distance: %.2f\n", dist)
    return 0
```

### 枚举使用

```coffee
enum Color:
    Red
    Green
    Blue

def get_color_name(c: Color) -> str:
    match c:
        Color.Red -> "Red"
        Color.Green -> "Green"
        Color.Blue -> "Blue"

def main() -> int:
    let red: Color = Color.Red
    return 0
```

### 数组和循环

```coffee
from libc import printf of c

def main() -> int:
    let arr: [int; 5] = [1, 2, 3, 4, 5]
    let total: int = 0
    for item in arr:
        total = total + item
    printf("Sum: %d\n", total)
    return 0
```

---

## 附录

### 关键字和上下文用词

```
def, class, type, packed, enum, of
if, elif, else, while, for, in, match
let, take, mut, clone, del, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, str, void
```

`c` 用于 `c def` 和 `of c`。`from`、`import`、`interface`、`with`、`raises`、`try`、`except` 和 `catch` 在对应语法中按上下文识别。

### 运算符与分隔符

```
+ - * / // % = += -= *= /= //= %= < > <= >= == != ~ and or not << >>
-> .. . ( ) [ ] ; : , & &mut | ^ @ ?
```

### 转义字符

| 转义字符 | 含义 |
|----------|------|
| `\n` | 换行 |
| `\t` | 制表符 |
| `\"` | 双引号 |
| `\\` | 反斜杠 |
| `\'` | 单引号 |
| `\0` | 空字符 |
| `\r` | 回车 |
| `\xHH` | 两位十六进制数表示的字节 |
