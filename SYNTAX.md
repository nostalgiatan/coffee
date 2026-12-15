<a id="coffee-语言语法参考"></a>

# Coffee syntax reference

[简体中文](SYNTAX.zh-CN.md)

<a id="目录"></a>

## Contents

1. [Overview](#overview)
2. [Lexical rules](#lexical-rules)
3. [Type system](#type-system)
4. [Statements](#statements)
5. [Expressions](#expressions)
6. [Control flow](#control-flow)
7. [Functions](#functions)
8. [Classes and objects](#classes-and-objects)
9. [Enums](#enums)
10. [Module imports](#module-imports)
11. [Package dependencies](#package-dependencies)
12. [Generics](#generics)
13. [Memory management](#memory-management)
14. [Error handling](#error-handling)
15. [C interoperability](#c-interoperability)
16. [Operator precedence](#operator-precedence)
17. [Examples](#examples)
18. [Appendix](#appendix)

---

<a id="概述"></a>

## Overview

This reference covers the Coffee syntax accepted by the current self-hosted compiler. Use `.cf`
for Coffee source files and `.cfc` for C function declarations. To get started, run the
[complete program in the README](README.md#第一个程序).

Define the entry point as `def main() -> int:` to return an exit status, or as
`def main() -> void:` to exit with status 0 on normal completion.

Resource parameters borrow their arguments read-only by default. Use `mut x: T` to allow changes
or `take x: T` to transfer ownership to the function. Error declarations and handlers can name
`Error` or any of its subclasses.

---

<a id="词法规则"></a>

## Lexical rules

<a id="标识符"></a>

### Identifiers

An identifier starts with a letter or underscore. Subsequent characters can be letters, digits or
underscores.

```
[a-zA-Z_][a-zA-Z0-9_]*
```

**Valid identifiers**

```
foo, _bar, my_var_123, ClassName, my_function
```

**Keywords and reserved words**

```
def, class, type, packed, enum, of
if, elif, else, while, for, in, match
let, take, mut, clone, del, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, str, void
```

`take` and `mut` are reserved and cannot serve as identifiers. The name `c` has special meaning in
`c def` and `of c`. You can use it as an identifier elsewhere.

<a id="注释"></a>

### Comments

```coffee
# A line comment extends to the end of the line
#word is also a comment. The space after the hash is optional.
let n = 8 // 2  # Integer division

/* A block comment
can span multiple lines
*/
```

Inside string and character literals, the lexer reads comment markers such as `#` and `/*`
literally.

<a id="字符串字面量"></a>

### String literals

```coffee
"Hello, World!"      # Plain string
"Line 1\nLine 2"     # String with an escape sequence
f"Hello {name}"      # Formatted string
```

---

<a id="类型系统"></a>

## Type system

<a id="基础类型"></a>

### Basic types

In `int(N)+`, `int(N)-` and `float(N)`, **N counts bytes**. Multiply by eight to get the width in
bits. `int(4)+` corresponds to C `int`.

| Type | Description | Width | C equivalent |
|------|------|------|-------------|
| `int` | Default integer | 8 bytes (64 bits) | `long long` |
| `int(1)+` | 1-byte signed integer | 8 bits | `int8_t` / `char` |
| `int(2)+` | 2-byte signed integer | 16 bits | `int16_t` / `short` |
| `int(4)+` | 4-byte signed integer | 32 bits | `int32_t` / `int` |
| `int(8)+` | 8-byte signed integer | 64 bits | `int64_t` / `long long` |
| `int(1)-` | 1-byte unsigned integer | 8 bits | `uint8_t` / `unsigned char` |
| `int(2)-` | 2-byte unsigned integer | 16 bits | `uint16_t` / `unsigned short` |
| `int(4)-` | 4-byte unsigned integer | 32 bits | `uint32_t` / `unsigned int` |
| `int(8)-` | 8-byte unsigned integer | 64 bits | `uint64_t` / `unsigned long long` |
| `float` | Default floating-point type | 8 bytes (64 bits) | `double` |
| `float(4)` | 4-byte floating-point number | 32 bits | `float` |
| `float(8)` | 8-byte floating-point number | 64 bits | `double` |
| `bool` | Boolean | 1 byte | `_Bool` / `bool` |
| `str` | String | Pointer | `const char*` |
| `void` | No value | — | `void` |

**Short names.** `i8`, `i16`, `i32` and `i64` denote signed integers of 1, 2, 4 and 8 bytes,
respectively. The corresponding unsigned types are `u8`, `u16`, `u32` and `u64`. `f32` and `f64`
stand for `float(4)` and `float(8)`.

Prefer `buf<u8>` when an unsigned type ends a generic argument list. In the long form, write
`buf<int(1)- >` with a space between the unsigned suffix `-` and the closing `>` so the lexer
won't read them as `->`. In `new_buf(int(1)-, n)`, the comma makes the extra space unnecessary. In
an expression, `float(4)` converts the integer 4 to the default floating-point type. Use `f32(x)`
to convert `x` to a four-byte float.

<a id="复合类型"></a>

### Compound types

<a id="数组"></a>

#### Arrays

```coffee
[T; N]      # Fixed-size array with a compile-time constant length N
[T]         # Slice with a dynamic length
```

**Example**

```coffee
let arr: [int; 5] = [1, 2, 3, 4, 5]
```

**Array and slice operations**

- A slice `[T]` is a fat pointer `{ ptr, i64 len }`. Coffee `def` functions can accept and return
  slices. `c def` functions cannot use `[T]`.
- Index an array with `array[index]`.
- Use `for x in …` to iterate over arrays, slices and `buf<T>` buffers of value types, or over
  tuples whose elements all have the same type.

<a id="元组"></a>

#### Tuples

```coffee
(T1, T2, T3, ...)      # Any number of types
```

**Example**

```coffee
let pair: (int, str) = (42, "hello")
let triple: (int, float, bool) = (1, 3.14, True)
```

<a id="函数类型"></a>

#### Function types

```coffee
def(T1, T2, ...) -> R     # Parameter types followed by the return type
```

**Example**

```coffee
let positive: def(int) -> bool = def(n: int) -> bool:
    return n > 0
```

<a id="引用类型"></a>

#### Reference types

```coffee
&T        # Shared reference
&mut T    # Mutable reference
```

Shared references of type `&T` are always read-only. The same rules apply to parameters and local
bindings. See [Parameters and borrowing](#parameters-and-borrowing).

<a id="泛型应用"></a>

#### Generic type arguments

```coffee
List<T>              # T is a type parameter declared on a class or function
List<int>            # Use int as the type argument
List<List<int>>      # Nested type arguments
```

Use `T: InterfaceName` to constrain a function's type parameter. See [Generics](#generics).

---

<a id="语句"></a>

## Statements

<a id="变量声明"></a>

### Variable declarations

Inside a function, the first assignment to an unbound simple name declares a local variable in the
current block. The compiler infers its type from the right-hand side. Assigning to an existing
name updates its binding. Assignments to fields or indexed elements and compound assignments such
as `+=` cannot declare variables.

```coffee
count = 1
count = count + 1
let small: i32 = 42
```

Use `let` for an explicit declaration, optionally with a type annotation. To update an existing
variable, assign to it directly.

```coffee
let x: int = 42
let y: float = 3.14
let name: str = "Coffee"
let enabled: bool = True
```

**Type inference.** Without an annotation, the variable takes the type of the value on the right.

```coffee
let n = 42                 # int
let ratio = 1.5            # float
let name = "Coffee"        # str
let p = P(x=1)             # P
let total = n + 8          # int
```

Numeric literals default to `int` or `float`, both eight bytes wide. Add an annotation for a
narrower type. An empty array `[]` needs type information. A call that returns `void` cannot
initialize a variable.

The default integer range is −2⁶³ through 2⁶³−1. A `u64` declaration accepts values up to 2⁶⁴−1.
The compiler rejects out-of-range literals at compile time and applies the same checks to binary,
octal, decimal and hexadecimal literals.

```coffee
let minimum: int = -9223372036854775808
let high: u64 = 0x89abcdef81234566
let maximum: u64 = 18446744073709551615
```

<a id="模块级-let"></a>

### Module-level `let`

A `let` outside a function declares a global variable. At the start of `main`, initializers run in
source order.

```coffee
let limit = 10
let greeting: str = "hi"
let table: [int; 3] = [1, 2, 3]
let origin: Point = Point(x=0, y=0)
```

The program owns its globals. You can read their fields, borrow them, modify elements or replace a
whole value. Reassignment releases the old resource. You cannot apply `take` to a global. You also
cannot remove a global resource with `del`, pass it to a `take` parameter or return it directly.
Use `clone greeting` for an independent copy.

<a id="赋值语句"></a>

### Assignment

```coffee
variable = value
```

**Example**

```coffee
x = 100
name = "Updated"
```

You can also assign to an array element or to a location through a mutable reference.

```coffee
a[i] = v      # Write an array element
*r = *r + 1   # Write through a mutable reference
```

In `*r = v`, `r` must be a mutable reference. Replacing a resource element in a `buf<T>` releases
the old element.

<a id="复合赋值"></a>

### Compound assignment

```coffee
t += 2    # t = t + 2
t -= 1
t *= 3
t %= 4
t //= 2   # Integer division. Use /= for floating-point division.
```

`t op= v` expands to `t = t op v`. The target can be a variable, field or indexed element. The
target expression may run twice, so avoid calls with side effects in the index.

<a id="return-语句"></a>

### `return` statements

```coffee
return value
return          # In a void function
```

**Example**

```coffee
def add(a: int, b: int) -> int:
    return a + b

def say_hello() -> void:
    print("Hello!\n")
    return
```

<a id="break-和-continue"></a>

### `break` and `continue`

```coffee
break       # Exit the loop
continue    # Skip to the next iteration
```

---

<a id="表达式"></a>

## Expressions

<a id="字面量"></a>

### Literals

```coffee
42          # Integer literal
0xFF 0b1010 0o17 1_000   # Hexadecimal, binary, octal and a digit separator
'a'         # Character literal with integer value 97. Escapes include '\n' '\t' '\\' '\'' '\0'.
3.14        # Floating-point literal
True        # Boolean true
False       # Boolean false
"hello"     # String literal
```

<a id="变量引用"></a>

### Variable references

```coffee
variable_name
```

<a id="二元运算符"></a>

### Binary operators

| Operators | Meaning | Precedence (highest first) |
|--------|------|--------|
| `*` `/` `//` `%` | Multiplication, floating-point division, integer division, remainder | 1 |
| `+` `-` | Addition, subtraction, string concatenation | 2 |
| `<<` `>>` | Left and right shifts | 3 |
| `&` | Bitwise AND | 4 |
| `^` | Bitwise XOR | 5 |
| `\|` | Bitwise OR | 6 |
| `<` `<=` `>` `>=` | Relational comparisons | 7 |
| `==` `!=` | Equality and inequality | 8 |
| `and` | Logical AND | 9 |
| `or` | Logical OR | 10 |

Bitwise operators bind more tightly than comparisons, so `x & 1 == 0` means `(x & 1) == 0`.

`and`, `or` and `not` accept only `bool` operands and produce a `bool`. Both `and` and `or`
short-circuit. As in Python, all comparisons, including `==` and `!=`, bind more tightly than
`not`. Next come `and` and then `or`.

```coffee
let x = 1
let y = 2
let ready = True
let paused = False
let ok = not x == y and ready or paused
# Equivalent to ((not (x == y)) and ready) or paused
```

Integer overflow wraps. The compiler inserts no division-by-zero checks, so make sure the divisor
is nonzero before using `//` or `%`. Arithmetic cannot mix `int` and `float`. Convert explicitly
with `float(x)` or `int(x)`.

**Division.** Both operands of `/` must be floating-point values. Use `//` for two integers. It
truncates toward zero as in C and rejects floating-point operands. Line comments start with `#`.

**Concatenation.** Adding two `str` values with `+` creates a new owned `str`. The operation
borrows both operands and leaves ownership unchanged.

<a id="一元运算符"></a>

### Unary operators

```coffee
-x           # Negation
not x        # Logical NOT
~x           # Bitwise complement
&x           # Shared borrow of a variable, field p.x or element a[i]
&mut x       # Mutable borrow
take x       # Explicit move into a position that requires ownership
clone x      # Make a copy
*r           # Dereference
```

<a id="函数调用"></a>

### Function calls

```coffee
function_name()
function_name(arg1, arg2)
function_name(arg1, arg2, arg3)
```

<a id="成员访问"></a>

### Member access

```coffee
object.field
object.method(args)
```

<a id="数组索引"></a>

### Array indexing

```coffee
array[index]
array[expression]
s[i]          # Read a str byte as int(1)-. An out-of-bounds index terminates the program.
```

String indexing takes O(1) time. The eight bytes immediately before the string data hold its
length.

<a id="内建函数"></a>

### Built-in functions

```coffee
len(x)        # Length as int. Counts bytes (including NUL) in str and elements in arrays, slices and buffers.
sizeof(T)     # Size in bytes. For a class, the size of the storage block for one instance.
panic("无法继续")  # Write the string to standard error and terminate the program
```

`len` and `sizeof` are reserved built-in names. A user-defined function with the same name takes
precedence. In a generic function or method, `sizeof(T)` uses the concrete type at
specialization. It reports a class instance's block size and includes padding in tuples.
The argument must be a single type name.

<a id="字符串借用"></a>

### Borrowing strings

A `text: str` parameter borrows the string by default and gives direct access to its bytes and
length. The caller retains ownership through all three calls in the loop below. The program
returns 24.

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

An explicit `text: &str` parameter accepts either `&text` or a string literal. For concrete shared
reference parameters such as `&str`, `&int`, `&float` and `&bool`, you may omit `&` before a local
variable or parameter name if its type matches exactly and the function does not return a
reference. Write `&` explicitly when passing objects to parameters such as `&User` or `&buf<T>`.
Ordinary resource parameters still borrow by default regardless of these conditions.

<a id="多行语句"></a>

### Multiline statements

A statement continues on the next line if a parenthesis or square bracket is still open or if the
line ends in a binary operator such as `+ - * / // % & | ^ << >> and or == != < > <= >=`. You can
include comments inside the delimiters.

```coffee
let total = add(1,
                2) +
            3
```

<a id="类型转换"></a>

### Type conversions

```coffee
int(value)       # Convert to an integer
float(value)     # Convert to a floating-point number
bool(value)      # Convert to a Boolean
```

<a id="元组字面量"></a>

### Tuple literals

```coffee
(value1, value2, value3)
(1, "hello", 3.14)
```

<a id="数组字面量"></a>

### Array literals

```coffee
[value1, value2, value3]
[1, 2, 3, 4, 5]
```

<a id="类实例构造"></a>

### Constructing class instances

Always construct class instances with parentheses. Supply each field as `field_name=expression`.
For a class without fields, use empty parentheses.

```coffee
class Point:
    x: int
    y: int

class Marker:

let point = Point(x=10, y=20)
let marker = Marker()
```

Ordinary classes do not accept positional field arguments. Named fields are specific to instance
construction. Pass arguments to ordinary functions by position. For the `raise Error(...)`
shorthand, see [Constructing errors](#constructing-errors).

<a id="格式化字符串"></a>

### Formatted strings

```coffee
f"Hello {name}, you are {age} years old!"
```

You can put any expression inside `{...}`, including `{n + 1}`, `{p.name}`, `{f(&s)}` and `{-n}`.
The result must be a `str`, an integer, a floating-point number or a `bool`. Other types produce
E104. Formatting reads a `str` without moving it.

Integers print in decimal. Floating-point numbers use the shortest decimal representation that
reads back as the same value. The formatter uses fixed-point notation for decimal exponents from
−4 inclusive to 16 exclusive. Examples include `5.0`, `0.1`, `1e+16`, `1.5e-07`, `inf` and `nan`.

If the character after `{` cannot start an expression, as with a space, the brace is literal. Use
`{{` and `}}` for literal braces. Expressions can contain string literals, as in `{name + "!"}`.

In `{expression:format}`, the format follows `[[fill]align][0][width][.precision][type]`. Use `<`,
`>` or `^` for alignment. Choose a fill character from ` 0-*_.#=+|~x`, including the initial
space. Use `x`, `X`, `b` or `o` to select an integer base. Floating-point values accept `f`.
Examples include `{n:5}`, `{s:*^9}`, `{n:08b}`, `{x:.2}` and `{x:8.3f}`.

Numbers default to right alignment. Strings and Booleans default to left alignment. For numbers,
`0` inserts padding zeros after the sign. A precision of `.N` (0 through 30) rounds the exact
decimal expansion to N places, with ties going to the nearest even digit.

The compiler reports E104 for a type, precision or zero-padding flag on `str` or `bool`, for
precision or `f` on an integer, or for an integer base on a float. The compiler includes the
numeric conversions from `coffee/rt/src/fmt.cf` as needed.

---

<a id="控制流"></a>

## Control flow

### Compile-time selection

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

Write a single-line `when` header and an indented suite. Nest suites at
module or statement scope. Only the first matching branch contributes
imports, declarations and executable statements. All branches need valid
lexical structure and conditions. Keep imports at module scope. A selected
suite inside a function must leave a valid function body.

Use `True`, `False`, `and`, `or`, `not`, parentheses, `==` and `!=`.
Compare `target.os`, `target.arch`, `target.format` (elf, pe, macho, wasm),
`target.abi`, `target.endian`, `host.os` and `host.arch` with double-quoted
names. Compare `target.pointer_bits` with an integer. The host runs the
compiler. The target runs the result. Use `-g` for `build.debug`, `--test`
for `build.test` and `--features=small,trace` for exact feature membership.
Conditions cannot invoke arbitrary functions or read environment variables.

<a id="if-语句"></a>

### `if` statements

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

**Example**

```coffee
if x > 0:
    printf("x is positive\n")
elif x < 0:
    printf("x is negative\n")
else:
    printf("x is zero\n")
```

<a id="while-循环"></a>

### `while` loops

```coffee
while condition:
    body
```

**Example**

```coffee
let i: int = 0
while i < 10:
    printf("i = %d\n", i)
    i = i + 1
```

<a id="for-循环"></a>

### `for` loops

```coffee
for variable in collection:
    body

for variable in range(start, end):
    body

for variable in start..end:
    body
```

**Example**

```coffee
for i in 0..10:
    printf("i = %d\n", i)

for item in items:
    printf("item = %s\n", item)
```

The half-open integer range `0..n` starts at 0 and excludes `n`. You can also use
`range(start, end)` or iterate over arrays, slices and `buf<T>` buffers of value types, as well as
tuples whose elements all have the same type.

<a id="match-语句"></a>

### `match` statements

```coffee
match value:
    pattern1 -> result1
    pattern2 -> result2
    _ -> default_result
```

**Example**

```coffee
def describe(x: int) -> str:
    match x:
        0 -> "zero"
        1 -> "one"
        _ -> "other"
```

To put multiple statements in an arm, start a new line after `->` and indent the statements one
level further.

```coffee
match e:
    E.A -> return 0
    E.B(n) ->
        let m = n + 1
        return m * 2
```

An or-pattern such as `A | B -> ...` can bind names. All alternatives must bind exactly the same
names with the same types. The arm owns any resources it binds, such as a `str` payload, whichever
alternative matched. Exhaustiveness checking considers every alternative.

```coffee
match e:
    E.A(n) | E.B(n) -> return n
    _ -> return 0
```

A value `match` evaluates its subject once and runs only the selected arm.
Every arm produces one expression of the same result type. The patterns
must cover every input. A guard alone cannot establish coverage.

Use indented arms for a whole initializer, assignment, return or arm value.
Inside a larger expression, put the arms in parentheses after the colon.
A trailing comma is allowed. Both forms work inside an async function.
Keep `await` in a separate statement.

```coffee
def score(ready: bool, count: int) -> int:
    return match ready:
        True -> 10 + match count: (0 -> 0, _ -> 2)
        False -> 0

def best(ready: bool) -> int:
    return score(ready, match ready: (True -> 1, _ -> 0))
```

The result must be concrete and cannot be `void`, a borrowed view or
`object`. Bind an owning result to a local before borrowing it. Direct
moves out of fields or indexed places are rejected. Use `clone` for a
copyable field. The compiler keeps earlier arguments alive while
evaluating a [nested match](coffee/ir/tests/test_match_expr_lifetime_run.cf).

When a standalone `match` is the
**last statement of a non-void function or method**, a bare expression in an arm supplies the
return value, just like `return <expression>`. Elsewhere, `match` discards arm values.

Every reachable path through a function with a return type other than `void` must return a value,
raise an error or terminate. Otherwise the compiler reports `missing return`. Methods can also
return a final expression. A direct call to `panic("消息")` or a `while True:` loop without a
`break` prevents control from reaching the end of the function.

---

<a id="函数"></a>

## Functions

### Async functions

A static application can keep an [imported resource](docs/reference/async.md#keeping-an-imported-owner-alive) across `await` when the portable library establishes its owning layout. Any declared release hook must have a binding. Import the class and any forwarding function before the task. Both accept `as` aliases. Cancellation cleans up owners still in the task.

```coffee
from std.tasks import Task, delay

async def later(mut task: Task) -> int:
    let value: int = task.value
    await delay(10)
    return value + 1
```

A top-level `async def` takes one mutable task and returns an integer.
Write `await` as a statement. It can appear in nested conditionals,
`while` loops, integer ranges and `match` arms whose patterns bind no names.
A `try` body may suspend and resume under the same handler. The first `await` in an `except` handler must be a direct statement. Save needed fields before suspending. The error binding ends at that wait.
Register the function with `Scheduler.spawn`. A direct call executes one
segment. The task frame can save initialized `int`, `bool` and owned `str`
locals. An ordinary class can survive a wait with or without
a custom destructor. Declare field types before the class and the class
before the task. [Nested buffers and fixed arrays](library/std/tests/test_async_container_shapes.cf)
can be mixed, including `buf<buf<Ticket>>` and `[buf<Ticket>; 2]`.
Use a direct constructor, a proven factory or a value `match` that
constructs the same class in every arm. [Resumable branches and loops](library/std/tests/test_async_owner_resume.cf)
can replace a class owner. Assignment drops the old value. A skipped
assignment keeps it. A [generic owner](library/std/tests/test_async_generic_owner.cf) keeps its
concrete layout.

[Shared and mutable references](library/std/tests/test_async_places.cf)
such as `let view = &box` and `let count = &mut box.n` are rebuilt after
the owner resumes. Fixed field paths, reference aliases and `&*view` can
cross a wait. In `&mut box.items[index()]`, the [index](library/std/tests/test_async_index.cf)
is evaluated once when the borrow begins. A [reference returned by a call](library/std/tests/test_async_projection.cf)
can also cross a wait if the compiler can prove a fixed path from the
first parameter or `self` to the result. Resume reuses the saved index or
the proven path without repeating the call. Slices and branch-dependent
return paths are excluded. See [waits and cancellation](docs/reference/async.md).

<a id="安全缓冲区-buft"></a>

### Safe buffers with `buf<T>`

A `buf<T>` tracks its length, starts zero-filled and releases its storage at the end of its scope.
Coffee keeps it distinct from a raw pointer. The compiled code uses a `{ptr, len}` pair, pointer
arithmetic and inline comparisons for bounds checks. The element type `T` can be a value type such
as `int`, `float` or `bool`, or a resource type such as `str` or a class. The buffer releases each
resource element before freeing the storage.

```coffee
let b: buf<int> = new_buf(int, 16)   # 16 elements, all zero
b[3] = 7                             # Out-of-bounds access terminates the program
let n = len(b)                       # Number of elements
b = buf_resize(b, 32)                # Copy retained elements and zero new ones. Assignment releases the old buffer.
memset(buf_ptr(b), 0, 8)             # buf_ptr exposes an object to C. Keep b alive throughout the call.
```

A `buf<T>` owns its storage. At the last use of `b`, `let c = b` transfers ownership. A plain
`b: buf<T>` parameter borrows the buffer. Use `mut b: buf<T>` to write elements or
`take b: buf<T>` to take ownership. An object releases its buffer fields when the object itself is
released. At the C boundary, bare `buf` denotes an owning pointer, as in `let p: buf = malloc(n)`.

`buf_ptr` accepts a buffer or a borrow of its descriptor. It returns the address of
the first element without moving the owner. Keep the storage alive and respect the
borrow during the C call. A read-only borrow must stay read-only in C.

With `&buf<T>` you can read elements by index, read the length or pass the buffer to a `[T]`
parameter. Use `&mut buf<T>` to write elements through a reference. Slices such as `b[lo..hi]`,
`b[lo..]` and `b[..hi]` are read-only views. An out-of-bounds slice terminates the program.
Currently, you can use a subslice directly in contexts such as a function argument or `len(...)`,
but you cannot save one with `let s = b[1..3]`.

`clone samples` creates an independent `buf<T>` and copies its owned elements recursively.
A raw `buf` has no element count. Raw buffers and resources with a destructor also
prevent cloning an aggregate that owns them. `buf_resize` leaves the original buffer
intact and copies the elements. It produces E104 if an element or a field it owns has a
destructor.

You can convert a buffer of known length directly to a fixed-size array by transferring its
storage. The element types must match and cannot have custom destructors. Initialize every element
first. The bounds check fails if the actual length differs from the positive integer N. After a
successful conversion, you can no longer use the original variable.

```coffee
def pair() -> [int; 2]:
    values = new_buf(int, 2)
    values[0] = 20
    values[1] = 22
    return (take values) as [int; 2]
```

<a id="指针与整数"></a>

### Pointers and integers

Conversions between integers and pointers require explicit casts. Both `let n: int = malloc(8)`
and `free(n)` are type errors. Use `malloc(8) as int` to get an integer and `n as object` to
convert it back to a pointer. The literal `0` is the only integer you can use directly as an
`object`. It denotes a null pointer. Using an `object` as a bare `buf` makes Coffee responsible
for freeing it. Use `p as str` to copy a C string into a Coffee string.

<a id="其他限制目前"></a>

### Current limitations

- Defining a function twice in the same scope produces E201. A dedent must return to an existing
  indentation level. Use `elif` for additional conditional branches.
- The compiler explicitly rejects tuple indexing such as `t.0`. Use a class with named fields.
- Functions can be values. Nested and anonymous functions cannot capture outer local variables.
  Inheritance provides no dynamic dispatch.

<a id="函数定义"></a>

### Function definitions

```coffee
def function_name(param1: type1, param2: type2) -> return_type:
    body

def id<T>(take x: T) -> T:
    return x
```

**Example**

```coffee
def add(a: int, b: int) -> int:
    return a + b

def greet(name: str) -> str:
    return f"Hello, {name}!"
```

The return type defaults to `void` when omitted, as in `def inc(mut x: int):`. To declare an error
that can propagate, put `raises E` after an explicit return type, including `-> void raises E` for
a function that returns no value.

<a id="参数与借用"></a>

### Parameters and borrowing

For a class such as `User`, the function signature determines what the function can do during the
call and who owns the argument afterward.

| Parameter | Call | Inside the function | After the call |
| --- | --- | --- | --- |
| `u: User` | `show(u)` | Borrow read-only, read fields and call read-only methods | The caller still owns `u` |
| `mut u: User` | `rename(u, name)` | Write fields and call mutable methods | The caller owns the updated `u` |
| `take u: User` | `save(u)` | Take ownership and store, return or release the resource | The caller must reassign the original variable before reading it again |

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

This program returns 9. Because `name` is a borrowed string, `clone name` gives the field an
independent copy. You cannot return a borrowed resource directly, move it into a field, pass it to
a `take` parameter or release it with `del`. Function types must also retain the `take` marker.
Borrowing the same object both read-only and mutably in one call produces E401. For example, this
happens if you pass `u` for both parameters of `(a: User, mut b: User)`.

<a id="可变参数与底层引用"></a>

#### Mutable parameters and explicit references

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

This program returns 2. A `mut x: T` parameter lets the function modify scalars, class fields and
buffer elements directly. Pass a writable location as in `inc(value)` or `inc(v.n)`, borrow
explicitly with `&mut value`, or pass an existing mutable reference. You cannot borrow temporaries
or globals mutably in this way.

Write `x: &mut T` for an explicit mutable reference. Read and write scalars through `*x`. Access
aggregate contents directly with `x.field` or `x[i]`. You cannot replace a whole class instance
with `*x = value`. Do not combine a reference type with `mut` or `take` before the parameter name.

A shared reference `&T` allows reads and calls to read-only methods. You cannot use it to write
fields or buffer elements, call `mut self` methods or supply a parameter that requires a mutable
borrow. These restrictions also apply to nested fields.

<a id="重新绑定字符串"></a>

#### Rebinding strings

With `mut s: str`, assignment and `+=` update the caller's string. With an explicit reference
`r: &mut str`, rebind the string using `*r = ...`. Neither form allows byte writes by index. The
caller retains ownership. You cannot move or release the string during the borrow.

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

When you export mutable scalar parameters with `--have-c`, the generated C header uses pointer
types. For example, `c def bump(mut n: int) -> void` corresponds to `void bump(long long* n)`.

<a id="c-abi-函数"></a>

### C ABI functions

```coffee
c def function_name(param1: type1, param2: type2) -> return_type:
    body
```

C code can call functions that use the C ABI.

**Example**

```coffee
c def coffee_add(a: int, b: int) -> int:
    return a + b
```

<a id="函数级错误处理"></a>

### Function-level error handling

Put `@catch(handler)` on its own line immediately before the function definition, at the same
indentation level as `def`. The handler takes one error parameter and returns the same type as the
annotated function. A local `try` takes precedence. See [Error handling](#error-handling) for a
complete example.

<a id="匿名函数"></a>

### Anonymous functions

```coffee
let callback: def(int) -> int = def(x: int) -> int:
    return x * 2
let result = callback(3)
```

A function type lists only the types of its parameters. An anonymous function must name its
parameters. To pass a callback to C, bind the function value with `let` and pass the variable as
the argument.

<a id="主函数入口"></a>

### Program entry point

```coffee
def main() -> int:
    return 0
```

---

<a id="类和对象"></a>

## Classes and objects

<a id="类定义"></a>

### Class definitions

```coffee
class ClassName:
    field1: type1
    field2: type2

    def method(self, param: type) -> return_type:
        body

class List<T>:
    len: int
```

**Example**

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

<a id="继承"></a>

### Inheritance

```coffee
class DerivedClass of ParentClass:
    field: type
```

**Example**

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

<a id="紧凑类位字段"></a>

### Packed classes and bit fields

The parser accepts the following syntax. The self-hosted backend does not guarantee a packed
layout for bit fields. Do not infer storage size or C struct layout from these declarations.

```coffee
packed class DataStruct:
    field1: type1:1    # 1-bit field
    field2: type2:7    # 7-bit field
```

<a id="构造函数"></a>

### Constructors

`Point(x=1, y=2)` initializes fields directly. The earlier `new` method has no `self` parameter,
so it is an ordinary static method. Use `.` for both static and instance calls, as in
`Point.new(1, 2)` and `p.get_x()`.

<a id="方法定义"></a>

### Method definitions

A field and a method can share a name. `p.x` and `p.x = n` access the field, while `p.x()` calls
the method. The compiler looks up fields and methods separately along the inheritance chain,
starting from the receiver's static type. If the field stores a function, retrieve it with
`f = p.x` and then call `f()`.

`self` is read-only by default. Declare `mut self` to write fields or call methods that modify the
receiver. The call site needs no extra marker.

```coffee
def main() -> int:
    p = Point.new(1, 2)
    p.set_x(42)
    return p.get_x()
```

---

<a id="枚举"></a>

## Enums

<a id="枚举定义"></a>

### Enum definitions

```coffee
enum EnumName:
    Variant1
    Variant2
    Variant3(field_type)
    Variant4(field1: type1, field2: type2)
```

**Example**

```coffee
enum Color:
    Red
    Green
    Blue
    Rgb(r: int, g: int, b: int)
```

<a id="枚举值与模式"></a>

### Enum values and patterns

Use dot notation for both enum variants and static methods, as in `Color.Red` and
`Point.new(0, 0)`.

```coffee
let color: Color = Color.Red

match color:
    Color.Red -> ...
    Color.Rgb(r, g, b) -> ...
    _ -> ...
```

<a id="枚举变体字段"></a>

### Variant fields

Enum variants can carry fields.

```coffee
# Unit variant without fields
Red

# Tuple-style variant with one field
Green(int)

# Variant with several named fields
Rgb(r: int, g: int, b: int)
```

---

<a id="模块导入"></a>

## Module imports

<a id="导入-coffee-模块"></a>

### Importing Coffee modules

Select the names to import at the top level of the file. You can mix functions and classes in one
list and give each name its own alias. Imports bind names only in the current file.

```coffee
from std.fs import File
from std.json import Json, json_field_str as field
from std import println as line, eprintln
from std.numbers import *
import std.strings as strings
```

- `from app.tools import f, g as other` looks up `app/tools.cf` and binds `f` and `other` in the
  current file.
- `from std.numbers import *` brings the module's names into scope so you can call
  `format_int(42)` directly. When modules declare the same name, resolve the conflict with named
  imports or module aliases.
- `import std.strings as strings` binds a module alias. Use it to access declarations such as
  `strings.trim(&text)`.

Keep each import on one line. Relative dots, parenthesized lists and trailing commas are invalid.
A direct call to `print("hello")` when `print` is unbound loads the standard library on demand.
Import other functions such as `println` explicitly. See
[Package dependencies](#package-dependencies) for search paths.

<a id="导入-c-函数"></a>

### Importing C functions

```coffee
from libc import function_name of c
from libm import function1, function2 of c
```

**Example**

```coffee
from libc import printf, fprintf, exit of c
from libm import sin, cos, sqrt of c
from mylib import my_function of c
```

The compiler has built-in signatures for libc and libm. For other libraries, place `.cfc`
declarations beside the source file, in `lib/` or in a directory specified with `-I`. Projects can
bind static libraries in the [Tea native dependency table](coffee/tea/NATIVE_DEPS.md). You can
also generate declarations from a header with `coffee2 -c header.h` and review the result. See
[Link a C library](docs/how-to/link-a-c-library.md).

Place C imports at module scope. Only an explicit symbol list may precede `of c`. Wildcards and
dotted library names are invalid. You can alias individual symbols, as in
`from libc import write as output, strlen of c`. The alias affects calls in the current file only.
The linker still uses the original symbol.

---

<a id="包依赖"></a>

## Package dependencies

For `std` and `std.*`, the compiler first searches the standard library specified with `-I` and
then tries `library/std/src` under the current directory. Outside the repository, pass
`-I <repo>/library/std/src` or `-I <repo>/library`. Other dependencies must also be available
locally.

When building with `tea`, set `include` in the `[build]` section of `coffee.toml`. Tests can add
`[test] include` paths. Use `tea init` to create the manifest, `tea lock` to record local
dependencies and `tea build --locked` to check the lockfile before compilation. See the
[Tea reference](docs/reference/tea.md).

From the repository root, compile the following example with
`coffee2 example.cf -I library/std/src -o example`. The program returns 42.

```coffee
from std.mem import IntBuf

def main() -> int:
    values = IntBuf.new()
    for i in 0..20:
        values.push(i + 1)
    let saved = take values
    return saved.get(1) + saved.get(19) + saved.length()
```

`IntBuf.push` grows the buffer automatically. An out-of-bounds `get` returns 0. `clone values`
copies the buffer and `take values` transfers ownership. Call `length()` for the current element
count.

---

<a id="泛型"></a>

## Generics

The self-hosted compiler instantiates generic functions and methods for concrete type arguments.

```coffee
class Box<T>:
    value: T

def id<T>(take x: T) -> T:
    return x

def main() -> int:
    let box: Box<int> = Box(value=1)
    return id(box.value)
```

You can nest type arguments, as in `Box<Box<int>>`. For ordinary generic functions, the compiler
infers types from the arguments. Here `id` returns its argument unchanged, so it declares
`take x: T`. This also lets it accept and return resources such as strings.

<a id="按类型解码-json"></a>

### Decoding JSON by type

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

This program returns 42. For `Json.parse<Config>(text)`, the `coffee2` driver generates a decoder.
Supply exactly one explicit type argument. The `<` must immediately follow the method name and the
`(` must immediately follow `>`. The call evaluates the text argument once. The decoder reads
fields in declaration order and propagates the reader's `Error` on failure.

The root type can be an ordinary top-level class with fields, a concrete generic class, a
variable-length array `buf<T>` or a fixed-size array `[T; N]`. Fields and elements can also use
`str`, `int`, `float`, `bool`, `i8`, `u8`, `i16`, `u16`, `i32` or `u32`. An integer
outside the destination range raises `JsonCode.Range` before conversion.

For a fixed-size array, N must be a positive decimal integer literal. The storage size in bytes
must fit in a signed 64-bit integer. The decoder checks the input length before decoding and
returns `JsonCode.Type` on a mismatch. A borrowed slice `[T]` cannot be a decoding result.

```coffee
from std.json import Json

class Node<T>:
    value: T
    children: buf<Node<T>>

def load_nodes(text: str) -> buf<Node<int>> raises Error:
    return Json.parse<buf<Node<int>>>(text)?
```

The input `[{"value":1,"children":[]}]` represents a leaf node. Each recursive cycle must pass
through a `buf<T>` that can end the recursion with an empty array. The compiler rejects cycles
made up entirely of required objects or nonempty fixed-size arrays. It also rejects generic
recursion that keeps generating new types. Input can nest containers up to 128 levels deep,
counting the root as one level.

Decoding does not support empty classes, inheritance, interfaces, packed classes or classes that
define `__drop__`. It also excludes references, enums, user-defined type aliases and fixed-width
numeric fields. See [JSON decoding](coffee/driver/JSON_DECODE.md) and
[field reading rules](library/std/JSON.md).

<a id="接口约束"></a>

### Interface constraints

An `interface` declares a set of instance methods without bodies. At a generic function call, the
compiler checks that the argument type provides the required methods and then generates code for
that concrete type.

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

This program returns 42. `Box` needs no explicit declaration that it implements `Sized`. Interface
methods can take `self` or `mut self`. Implementations must match the receiver
mode exactly. A shared reference cannot satisfy a mutable receiver. Check
the same contract across imports, including parameter ownership,
return type and error declaration. Put constraints on the function's type parameters. You can
constrain several parameters at once. An interface remains a generic constraint.

A requirement with read-only `self` can also be satisfied by a function
field of the same name. The field takes just the explicit arguments. When its type is a
[type parameter](coffee/ir/tests/test_interface_callback_param.cf), the compiler
checks the instantiated function signature.
Parameter ownership, types, return type and error declaration must match.
The compiler generates an indirect call that reads the field each time.
Changing the field changes the next call. A field cannot implement a
`mut self` requirement. See the [callback examples](coffee/ir/tests/test_callback_dispatch.cf).

---

<a id="内存管理"></a>

## Memory management

Integers, floating-point numbers and Booleans can be copied, as can tuples and fixed-size arrays
containing only value types. Owners are responsible for releasing resources such as class
instances, `str`, enums with payloads, `buf` and `buf<T>`. To determine whether an operation
transfers ownership, first check whether the destination needs to own the value.

- **Function calls.** Ordinary resource parameters and `self` borrow read-only by default. `mut`
  allows updates while the caller keeps ownership. Only a `take` parameter takes ownership. See
  [Parameters and borrowing](#parameters-and-borrowing).
- **Implicit moves.** Initialization, assignment, return, passing an argument to a `take`
  parameter and constructing an object or container can move a resource variable implicitly. If
  any subsequent path uses the variable again, including the next iteration of a loop, the
  compiler reports E302. To keep the original, use `clone` if the type supports copying.
- **Moving out of storage.** You cannot move a resource directly out of a field, indexed element
  or dereferenced location, as in `return p.name` or `let x = a[i]`. Borrow the value or write
  `return clone p.name`. Reading after an explicit move produces E300. Reading after an early drop
  produces E301. Reassignment gives the variable a new value.
- **Scope exit.** Resources still owned at the end of a scope are released automatically. Arrays,
  tuples, classes and buffers release the elements or fields they own. References and slices leave
  the underlying object intact. Use `del` for early release.
- **C handles.** Coffee never automatically calls `free` on the target of an `object` handle. Bare
  `buf` owns a pointer that `free` can release, as in `let p: buf = malloc(n)`. Wrap handles that
  require a special release function in a class with `__drop__`.

See the [resource contract tests](coffee/ir/tests/test_resource_contract.cf) and
[storage categories](coffee/types/STORAGE.md).

<a id="移动操作转移所有权"></a>

### Transferring ownership with `take`

```coffee
let source = "Coffee"
let target = take source
```

`take source` explicitly transfers ownership to `target`. Use it wherever the destination accepts
ownership, including initializers, arguments to `take` parameters and return values. The operand
must name a movable local variable or an owning parameter. Borrowed resources, references, fields,
indexed elements, dereferences, temporaries and globals are invalid operands. You also cannot move
a value while a borrow is active.

Scalars normally copy, but `let b = take a` invalidates `a` even if it is an integer. Reading `a`
before assigning it a new value produces E300.

<a id="克隆操作创建副本"></a>

### Cloning values

```coffee
let source = "Coffee"
let backup = clone source
let target = take source
```

Cloning leaves `source` usable. After you move it to `target`, `backup` still holds an independent
copy.

For a class that supports cloning, `clone` makes deep copies of nested strings, class instances,
arrays of resources, tuples and typed buffer fields. For `object`, references and slices, it
copies only the handle or view. A typed `buf<T>` supports direct cloning if its elements can be cloned. The
compiler rejects `clone` with E104 for classes that define `__drop__` and for aggregates that own
such resources directly or indirectly.

`match` reads the value being matched. Each resource bound in a pattern, such as the string in
`E.S(s)`, is a copy owned by the arm. You can move it within that arm. Otherwise the arm releases
it on exit. Binding a resource that cannot be copied produces E104. Use `_` to ignore a value
without copying it. The compiler also checks these rules in generic functions once it knows the
concrete types.

<a id="删除操作"></a>

### Dropping values with `del`

```coffee
del variable
del var1, var2, var3
```

`del` releases a value you still own before the end of its scope. You cannot use `del` on a
borrowed variable. Once a resource moves into a class, tuple or array literal, the original
variable loses ownership. Applying `del` to it then produces E300. To keep the original variable,
write `clone` explicitly when constructing the container.

<a id="自动清理与-with"></a>

### Automatic cleanup and `with`

An ordinary or generic class can define a non-generic `def __drop__(self) -> void:` method. It takes only
the receiver, returns `void` and cannot declare `raises`. The compiler calls it automatically when
releasing the instance. You cannot call it manually. If you release an ordinary local resource
early with `del`, the compiler skips it at scope exit.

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

The program releases `inner` before `outer` and returns 21. The statement
`with expression as name:` binds a resource within the block. Normal exit, early return and error
propagation all release resources acquired so far.

You can borrow a resource bound by `with`. You cannot move it, return it directly, pass it to a
`take` parameter, rebind it or release it early with `del`. You can return an independent value
read from the resource.

```coffee
from std.fs import File

def read_text(path: str) -> str raises Error:
    with File.open(path)? as file:
        return file.read()?
```

`File.open` opens a file for reading. `read` reads from the current offset to the end of the file.
Reading again yields an empty string. `File.__drop__` closes the file descriptor. The caller owns
the string returned by `read_text`.

<a id="借用"></a>

### Borrowing

```coffee
let x = 1
let y: &int = &x
let before = *y
let z: &mut int = &mut x
*z = before + 1
```

You can borrow a variable, a field such as `p.x` or an indexed element such as `a[i]`. For known
functions and methods, the compiler tracks which inputs a returned reference might come from. It
checks for aliases after forwarding and reassignment. See the
[ownership rules](coffee/own/RULES.md).

- A location can have multiple shared borrows at once or one exclusive mutable borrow.
- During a borrow, you cannot assign to the borrowed location through the original variable or use
  `take` or `del` on it.
- During a mutable borrow, you cannot use the borrowed location as an ordinary value.
- You cannot return the address of a local variable or of a by-value parameter itself. You can
  return a reference obtained from a reference parameter.
- A borrow lasts until the last use of the reference that holds it. An unsaved borrow expires at
  the end of the statement.

---

<a id="异常处理"></a>

## Error handling

<a id="声明传播与局部处理"></a>

### Declaring, propagating and handling errors locally

`raises E` declares one error type. `E` must be the built-in `Error` or a subclass. An `Error`
suffix on a name has no special meaning. Declarations and handlers accept only the specified type
and its subclasses. For `raise`, the compiler checks the static type of the raised value. For a
call, it checks the callee's `raises` declaration.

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

This program returns 42. A `Missing` error can propagate through `raises IOError`. Since `relay`
declares that it can raise any `IOError`, the caller can use `except IOError` or `except Error`.
Handling only `except Missing` produces E113.

- In a function that declares `raises E`, use `f()?` to propagate a failed call. On success, the
  expression evaluates to the normal return value. A direct `raise` needs no `?`.
- Each `try` has exactly one `except E as err`. On failure, the program cleans up the scopes it
  leaves before entering the nearest handler. Calls inside the `try` block can omit `?`. Adding it
  still routes errors to the current handler. Inside a handler, use `raise err` to rethrow the
  error to an outer scope.
- **The compiler checks only the nearest handler.** An incompatible inner `except` produces E113
  even when an outer `except Error`, a function-level `@catch` or a broader `raises` could accept
  the error. The compiler also reports E113 if no handler or propagation declaration covers the
  error.
- Applying `?` to a call that declares no errors produces E114. So does adding `raises` to a
  top-level `main`, a `c def` or a function annotated with `@catch`. The entry point `main` must
  handle errors declared by its callees. If `main` itself executes an uncaught `raise`, the
  program reports the error and exits with status 1.
- `panic(message)` takes one string, writes it to standard error and terminates the program.
  Neither `except` nor `@catch` can recover from `panic`.

<a id="构造错误"></a>

### Constructing errors

The built-in `Error` has three fields, `code: int`, `note: str` and `e: object`. Reading
`err.message` gives the contents of `err.note`. If a subclass declares its own `message` field,
that field holds a separate value.

| Direct raise | `code` | `message` |
| --- | --- | --- |
| `raise Error(42)` | 42 | Empty string |
| `raise Error("磁盘错误")` | -1 | `"磁盘错误"` |
| `raise Error(42, "磁盘错误")` | 42 | `"磁盘错误"` |

These forms set `e` to a null pointer. They also work for error subclasses with no additional
fields anywhere along the inheritance chain. `raise Error()` is invalid. If the subclass or any
intermediate parent adds fields, construct the error with named fields for both the base fields
and the extra data.

```coffee
class ParseError of Error:
    offset: int

def fail() -> int raises ParseError:
    raise ParseError(code=1, note="格式错误", e=0, offset=42)
```

<a id="函数级恢复"></a>

### Function-level recovery

`@catch(handler)` handles errors in the current function that a local `try` does not handle. The
handler must be a separate, non-generic function with exactly one ordinary error parameter,
without `mut` or `take`. It cannot declare `raises`. Its return type must match the annotated
function's return type exactly.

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

The current function releases its resources before invoking the handler. The handler's return
value becomes the result of the current function, so `divide(8, 0)` returns 42 and `divide(8, 2)`
returns 4. A handler can have its own `@catch` for new errors. A handler chain that points back to
itself directly or indirectly produces E100. See the
[handler tests](coffee/ir/tests/test_catch.cf) and
[typed error tests](coffee/ir/tests/test_typed_errors.cf) for more examples.

<a id="用枚举表示结果"></a>

### Returning results with enums

When callers need to distinguish success from failure, return an enum with a payload and use
`match` at the call site.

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

<a id="c-语言互操作性"></a>

## C interoperability

<a id="cfc-文件c-函数声明"></a>

### C function declarations in `.cfc` files

A `.cfc` file describes C function signatures.

```coffee
# libc.cfc
c def printf(format: str, args: object) -> int(4)+:
c def puts(s: str) -> int(4)+:
c def exit(status: int) -> void:
```

<a id="c-函数导入"></a>

### C function imports

```coffee
from libc import printf, fprintf, exit of c
from libm import sin, cos of c
```

<a id="c-函数类型映射"></a>

### C type mappings

| Coffee type | C type |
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

<a id="coffee-函数导出到-c"></a>

### Exporting Coffee functions to C

```coffee
c def coffee_function(param: type) -> return_type:
    body
```

---

<a id="运算符优先级"></a>

## Operator precedence

The following list runs from highest to lowest precedence.

1. Calls `()`, member access `.` and indexing `[]`. Chain them freely, as in `a[1].x`,
   `c.me().get()` and `mk()[2]`.
2. High-precedence unary operators `~`, `-`, `&`, `&mut`, `*`, `take` and `clone`
3. Multiplication, division and remainder `*`, `/`, `//` and `%`
4. Addition and subtraction `+` and `-`
5. Shifts `<<` and `>>`
6. Bitwise AND `&`
7. Bitwise XOR `^`
8. Bitwise OR `|`
9. Relational comparisons `<`, `<=`, `>` and `>=`
10. Equality and inequality `==` and `!=`
11. Logical NOT `not`
12. Logical AND `and`
13. Logical OR `or`

Assignment with `=` is a statement.

---

<a id="示例"></a>

## Examples

### Hello World

```coffee
def main() -> int:
    print("Hello, World!\n")
    return 0
```

<a id="类和方法调用"></a>

### Classes and method calls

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

<a id="枚举使用"></a>

### Using enums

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

<a id="数组和循环"></a>

### Arrays and loops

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

<a id="附录"></a>

## Appendix

<a id="关键字和上下文用词"></a>

### Keywords and contextual keywords

```
def, class, type, packed, enum, of
if, elif, else, while, for, in, match
let, take, mut, clone, del, raise, return, break, continue
use, as
True, False, and, or, not
int, float, bool, str, void
```

`c` has special meaning in `c def` and `of c`. The compiler recognizes `from`, `import`,
`interface`, `with`, `raises`, `try`, `except` and `catch` in their respective contexts.

<a id="运算符与分隔符"></a>

### Operators and delimiters

```
+ - * / // % = += -= *= /= //= %= < > <= >= == != ~ and or not << >>
-> .. . ( ) [ ] ; : , & &mut | ^ @ ?
```

<a id="转义字符"></a>

### Escape sequences

| Escape | Meaning |
|----------|------|
| `\n` | Newline |
| `\t` | Tab |
| `\"` | Double quote |
| `\\` | Backslash |
| `\'` | Single quote |
| `\0` | Null character |
| `\r` | Carriage return |
| `\xHH` | Byte specified by two hexadecimal digits |
