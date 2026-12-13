# Coffee 语言语法参考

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

本页描述当前自举编译器使用的 Coffee 语法。源文件用 `.cf`，C 函数声明文件用 `.cfc`。初次使用可先运行 [README 的完整程序](README.md#第一个程序)。

程序入口写成 `def main() -> int:` 或 `def main() -> void:`。前者返回退出码，后者正常结束时退出码为 0。

### 与第一代的差异

- 第一代 Rust/LLVM 编译器已归档，见 [历史文档](docs/legacy-rust/README.md)。它不支持本页的新拼写，也不支持复合赋值、完整的格式化字符串或存放资源元素的 `buf<T>`。
- 自举编译器没有移植第一代的包管理、C 依赖图、LLVM 输出和整数溢出、除零检查。下标越界仍会终止程序。详见[现状](docs/explanation/status.md)和[兼容测试说明](coffee/compat/README.md)。
- 普通资源参数默认只读借用。用 `mut` 允许修改，用 `take` 接收所有权。错误声明和处理器可以指定 `Error` 或其子类。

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
let, take, mut, clone, copy, del, clean, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, string, str, void
```

`take` 和 `mut` 是保留字，不能用作标识符。`c` 在 `c def` 和 `of c` 中有特殊含义，其他位置可以作为名字。`copy` 与 `clean` 仍可被解析，但类型检查为错误，不是受支持的操作。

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
f"Hello {name}"      # 格式化字符串（f-string）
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
| `str` / `string` | 字符串类型 | 指针 | `const char*` |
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
&mut T    # 可变引用，也可写 mut T
```

局部共享别名只读。底层 `&T` 形参对聚合内容的写入有例外，见[参数与借用](#参数与借用)。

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

也可用 `let` 显式声明并选择是否标注类型。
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

### 模块级 `let`

函数外的 `let` 是全局变量，在 `main` 开头按书写顺序求值：

```coffee
let limit = 10
let greeting: str = "hi"
let table: [int; 3] = [1, 2, 3]
let origin: Point = Point { x: 0, y: 0 }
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

`t op= v` 就是 `t = t op v`，目标可以是变量、字段或下标。目标表达式可能求值两次，所以不要在下标里放有副作用的调用。自举编译器支持；Rust 版（stage0）不支持。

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
&mut x       # 可变借用，也可写 mut x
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

`len` 和 `sizeof` 是保留的内建名；用户自己定义了同名函数时以用户的为准。`sizeof` 暂不能用在泛型函数体里对类型参数求值。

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

括号 `() [] {}` 未闭合，或行尾是二元运算符（`+ - * / // % & | ^ << >> and or == != < > <= >=` 等）时，下一行继续同一条语句，括号内可以夹注释；报错行号仍指向原始行。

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

### 结构体字面量

用类名和命名字段构造对象。下列两种写法等价。

```coffee
Point(x=10, y=20)
Point { x: 10, y: 20 }
```

只有直接跟在名字后的第一个实参形如 `字段名=表达式` 时，圆括号才按字段列表解析，后续字段也要命名。`Point()` 和 `Point(10, 20)` 按普通调用解析。命名构造不提供通用的函数关键字实参。

### 格式化字符串 (f-string)

```coffee
f"Hello {name}, you are {age} years old!"
```

`{...}` 里可以写任意表达式（`{n + 1}`、`{p.name}`、`{f(&s)}`、`{-n}`），类型必须是 `str`、整数、浮点或 `bool`，别的类型是 E104。`str` 只是被读取，不会移走；整数按十进制打印，浮点打印成能读回同一个值的最短十进制（`5.0`、`0.1`、`1e+16`、`1.5e-07`、`inf`、`nan`；指数在 -4 到 16 之间用小数点形式）。`{` 后面不是表达式开头（比如空格）时按字面字符处理。`{{` 和 `}}` 是字面的大括号；表达式里可以写字符串字面量（`{name + "!"}`）。

`{表达式:格式}` 的格式是 `[[填充]对齐][0][宽度][.小数位][类型]`：对齐 `<` `>` `^`，填充是 ` 0-*_.#=+|~x` 之一，类型 `x` `X` `b` `o`（整数的进制）或 `f`（浮点）。例：`{n:5}`、`{s:*^9}`、`{n:08b}`、`{x:.2}`、`{x:8.3f}`。数字默认靠右，`str` / `bool` 默认靠左；`0` 在符号后补零（不能和 `str` / `bool` 同用）；`.N`（0 到 30）按最近偶数舍入，是精确的十进制展开。`str` / `bool` 不能带类型和小数位，整数不能带小数位和 `f`，浮点不能带进制类型，否则是 E104。数字转文字是 Coffee 自己写的（`coffee/rt/src/fmt.cf`），不依赖 C 库；只有用到时编译器才把它加进程序。自举编译器支持完整形式；Rust 版（stage0）只认 `{变量名}`。

---

## 控制流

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

`match` 是语句，不是可以放在 `let` 右侧的表达式。当它是**非 void 函数（或方法）的最后一条语句**时，写成裸表达式的分支值就是返回值（等价于 `return <表达式>`）。其它位置的 `match` 分支值会被丢弃。

非 `void` 函数的每条可达路径都要返回值、抛错或终止，否则报 `missing return`。方法还可以用末尾表达式返回值。直接调用 `panic("消息")` 和没有 `break` 的 `while True:` 都会阻止控制流落到函数末尾。

---

## 函数

### 安全缓冲区 `buf<T>`

`buf<T>` 是带长度、自动清零、作用域结束自动释放的缓冲区，语言层面不是裸指针；编译后只剩 `{ptr, len}` 一对值和指针算术，检查是内联的比较。元素 `T` 可以是 `int`、`float`、`bool` 等值类型，也可以是 `str` 或类。资源元素会在释放缓冲区前逐个释放。

```coffee
let b: buf<int> = new_buf(int, 16)   # 16 个元素，全部为 0
b[3] = 7                             # 越界会终止程序
let n = len(b)                       # 元素个数
b = buf_resize(b, 32)                # 新缓冲区：独立复制保留的元素，新增部分清零，消耗旧缓冲区
memset(buf_ptr(b), 0, 8)             # buf_ptr 显式取出 object 交给 C，调用期间 b 必须还活着
```

`buf<T>` 拥有存储块。`let c = b` 在最后一次使用时转移所有权，普通参数 `b: buf<T>` 只借用。写元素用 `mut b: buf<T>`，接管缓冲区用 `take b: buf<T>`。字段里的缓冲区随所属对象一起释放。裸 `buf` 是 C 边界上的拥有型指针，例如 `let p: buf = malloc(n)`。

`&buf<T>` 和 `&mut buf<T>` 可读下标和长度。`&buf<T>` 也可传给 `[T]` 参数。切片 `b[lo..hi]`、`b[lo..]`、`b[..hi]` 是只读视图，越界会终止程序。子切片目前只能直接用在实参、`len(...)` 等位置，不能保存为 `let s = b[1..3]`。

不能直接 `clone` 一个 `buf<T>`。克隆允许复制的类时，其中的缓冲区字段和资源元素会独立复制。`buf_resize` 保留原缓冲区并复制元素，元素自身或其拥有的字段带有析构方法时会报 E104。

### 指针与整数

整数不会隐式变成指针，指针也不会隐式变成整数：`let n: int = malloc(8)` 和 `free(n)` 都是类型错误，要写 `malloc(8) as int`、`n as object`。字面量 `0` 是唯一能直接当 `object` 的整数（空指针）。`object` 可用作裸 `buf`，这会把释放责任交给 Coffee。把 C 字符串复制成 Coffee 字符串要写 `p as str`。

### 其他限制（目前）

- 同一作用域重复定义函数是 E201。缩进必须回到某个已有层级。`else if` 等价于 `elif`。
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
    inc(mut value)
    return value
```

上例返回 2。`mut x: T` 可以直接改整数、浮点数或布尔值，也可修改类的字段和缓冲区的元素。`mut x: str` 不受支持。调用时可省略 `mut`，也可以显式写 `mut value`、`&mut value` 或传已有可变引用。实参须可写，例如局部变量、可写字段 `inc(v.n)` 或元素。临时值和全局变量不能直接作可变借用目标。

`x: &mut T` 也可写成 `x: mut T`。显式引用通过 `*x` 读写标量，直接用 `x.field` 或 `x[i]` 访问聚合内容。不能通过 `*x = value` 整体替换字符串或类实例。不要在参数名前的 `mut` 或 `take` 上叠加引用类型。

当前编译器仍允许通过底层 `&T` 函数形参写聚合内容，例如 `def edit(p: &Point):` 中的 `p.x = 1`。对局部对象 `p` 建立共享别名 `alias = &p` 后，写入 `alias.x` 会报 E303。普通资源参数 `p: Point` 也只读。需要修改对象的接口请声明 `mut p: Point`。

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

`Point(x=1, y=2)` 直接初始化字段。上例的 `new` 没有 `self`，是一个普通静态方法，调用写作 `Point.new(1, 2)`。`Point::new(1, 2)` 也可用。

### 方法定义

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

在文件顶层用 `from ... import ...` 选择名字，每个名字可单独指定别名。导入只绑定到当前文件。

```coffee
from std.fs import File
from std.json import Json, json_field_str as field
from std import println as line
```

`from app.tools import f` 查找 `app/tools.cf`。导入行暂不支持相对路径、括号列表、尾逗号或 `import *`。直接调用未绑定的 `print("hello")` 会按需加载标准库，`println` 等其他函数要显式导入。

原有的 `use` 仍可使用。

```coffee
use module_name
use module_name as alias
```

### 导入模块中的特定功能

```coffee
use function_name in module_name
use function_name as alias in module_name
use fn_a, fn_b in module_name
use * in module_name
```

`use f as g in m` 在本文件里把函数 `f` 叫作 `g`，每个名字可以各带一个 `as`。用 `use left as a` 和 `use right as b` 可以分别访问 `a.value()` 和 `b.value()`。限定名称必须在对应文件中声明。两个开放导入引入同名声明会报冲突。驱动仍会把模块展开到一个文本中，开放导入的唯一名字可能跨文件可见。详见[模块隔离与冲突诊断](coffee/driver/MODULES.md)。

逗号列表可以同时导入函数和类。`use * in m` 开放整个模块。C 的多符号导入写成 `use a, b in libc of c`。

在 Linux 上做原始指针偏移时，参考[标准库 sys](library/std/src/sys.cf) 的显式转换。优先用带类型的 `buf<T>` 和下标。

### 导入 C 函数

```coffee
use function_name in libc of c
use function1, function2 in libm of c
```

**示例**:
```coffee
use printf, fprintf, exit in libc of c
use sin, cos, sqrt in libm of c
use my_function in mylib of c
```

libc 和 libm 的签名已内置。其他库的 `.cfc` 声明放在源文件旁、`lib/` 或 `-I` 指定的目录中。也可用 `coffee2 -c header.h` 从头文件生成声明，再检查结果。详见[链接 C 库](docs/how-to/link-a-c-library.md)。

`use` 写在模块顶层、函数定义之前。

---

## 包依赖

`std` 和 `std.*` 优先使用 `-I` 指定的标准库，再尝试当前目录下的 `library/std/src`。在仓库外可传 `-I <仓库>/library/std/src` 或 `-I <仓库>/library`。其他依赖也需放在本地。用 `tea` 构建时，在 `coffee.toml` 的 `[build]` 中设置 `include`，测试还可以添加 `[test] include`。详见 [tea 参考](docs/reference/tea.md)。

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

`IntBuf.push` 自动扩容，`get` 越界返回 0。`clone values` 会复制缓冲区，`take values` 会转移所有权。底层字段已由 `p` 和 `cap` 改为 `items: buf<int>`，请用 `length()` 获取实际元素个数。

第一代的 `[dependencies.packages]`、`[dependencies.c_libraries]`、`coffee fetch` 和 `coffee std install` 均未移植。

<details>
<summary>仅供识别第一代项目的配置，自举工具链不支持</summary>

```toml
[dependencies.c_libraries.z]
headers = ["zlib.h"]
```

```toml
[dependencies.packages.foo]
url = "https://example.com/foo.tar.gz"
hash = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

[dependencies.packages.local_bar]
path = "../bar"
```

</details>

---

## 泛型

自举编译器按具体类型参数实例化泛型函数和方法。

```coffee
class Box<T>:
    value: T

def id<T>(take x: T) -> T:
    return x

def main() -> int:
    let box: Box<int> = Box { value: 1 }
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

目标须为有字段的顶层普通类。字段可以是 `str`、`int`、`float`、`bool` 或同样满足条件的嵌套类。带 `__drop__` 的类不能从 JSON 构造。暂不支持继承、泛型类、紧凑类、递归类型、超过 128 层的对象，以及数组、引用、枚举、类型别名或定宽数值字段。详见 [JSON 解码](coffee/driver/JSON_DECODE.md)和[字段读取规则](library/std/JSON.md)。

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
    let b = Box { n: 42 }
    return measure(b)
```

上例返回 42。`Box` 不用显式声明实现 `Sized`。接口方法可以声明 `self` 或 `mut self`，实现应与接口的参数、返回类型及错误声明匹配。约束写在函数的类型参数上，可同时约束多个类型参数。接口不能用作运行时值类型，也没有虚表或动态分派。

---

## 内存管理

整数、浮点数、布尔值和只含值类型的元组、定长数组可以复制。类、`str`、带载荷的枚举、`buf`、`buf<T>` 等资源由所有者负责释放。判断一次操作是否转移所有权，先看目标是否需要拥有这个值。

- **调用函数**时，普通资源形参和 `self` 默认只读借用。`mut` 允许修改，所有权仍在调用方。只有 `take` 形参接管资源。详见[参数与借用](#参数与借用)。
- **初始化、赋值、返回、传给 `take` 形参、构造对象或容器**时，资源变量若在后续所有路径上都不再使用，可以隐式移动。否则报 E302。循环回到下一轮也算一条路径。要保留原值，可对允许复制的类型使用 `clone`。
- 不能直接从字段、下标或解引用的位置搬出资源，例如 `return p.name`、`let x = a[i]`。可借用或写 `return clone p.name`。显式移动后再读报 E300，提前释放后再读报 E301。重新赋值后变量持有新值。
- 作用域退出时自动释放仍持有的资源。数组、元组、类和缓冲区会释放所拥有的元素或字段。引用和切片不释放底层对象。`del` 可提前释放，`copy` 和 `clean` 不可用。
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

对允许克隆的类，`clone` 深复制嵌套的字符串、类、资源数组、元组和带类型的缓冲区字段。`object`、引用、切片只复制句柄或视图。裸 `buf` 和 `buf<T>` 不能直接克隆。定义了 `__drop__` 的类及直接或间接拥有这类资源的聚合值都禁止 `clone`（E104）。

`match` 读取被匹配的值。模式中绑定的资源（例如 `E.S(s)` 的字符串）是分支拥有的副本，可在分支内移动或在退出分支时释放。绑定禁止复制的资源会报 E104。无需读取时用 `_`，不会产生副本。泛型函数在具体类型确定后也检查这些限制。

### 删除操作

```coffee
del variable
del var1, var2, var3
```

`del` 提前释放仍持有的值。被借用的变量不能 `del`。资源移入类、元组或数组字面量后，原变量已经失去所有权，再执行 `del` 会报 E300。需要保留原变量时，在构造容器时显式写 `clone`。

### 自动清理与 `with`

非泛型类可定义非泛型方法 `def __drop__(self) -> void:`。除接收者外没有参数，返回 `void`，不能声明 `raises`。编译器在释放实例时自动调用它，禁止手动调用。用 `del` 提前释放普通局部资源后，离开作用域时不会再次释放。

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
c def printf(format: string, args: object) -> int(4)+:
c def puts(s: string) -> int(4)+:
c def exit(status: int) -> void:
```

### C 函数导入

```coffee
use printf, fprintf, exit in libc of c
use sin, cos in libm of c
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
| `string` | `const char*` |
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
2. 高优先级一元运算符 `~`、`-`、`&`、`mut`、`*`、`take`、`clone`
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
use printf in libc of c
use sqrt in libm of c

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
use printf in libc of c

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
let, take, mut, clone, copy, del, clean, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, string, str, void
```

`c` 用于 `c def` 和 `of c`。`from`、`import`、`interface`、`with`、`raises`、`try`、`except` 和 `catch` 在对应语法中按上下文识别。

### 运算符与分隔符

```
+ - * / // % = += -= *= /= //= %= < > <= >= == != ~ and or not << >>
-> :: .. . ( ) [ ] { } ; : , & | ^ @ ?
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
