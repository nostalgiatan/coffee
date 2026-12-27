# Type rules

The type checker resolves signatures and records argument conversions in
the typed tree. The [ownership checker](../own/RULES.md) uses that tree to
check moves, writes and loan lifetimes.

## Types

`int(N)+` / `int(N)-` (N bytes, signed/unsigned), `float(N)`, `bool`, `str`, `void`, `object`
(a raw C pointer), `buf<T>` / `buf` (owned buffer / raw owned pointer), `[T]` slice, `[T; N]`
array, `(A, B)` tuple, `&T` / `&mut T`, `def(A) -> R`, a class or enum, `Name<A>`.
The checker interns types so equal types have the same ID.

## Diagnostic recovery

After reporting an invalid expression, the checker assigns it the internal
type `Ty.Error`. Accepting that type everywhere prevents a single error
from causing further diagnostics. The built-in class `Error` used by
`raise` is a named type.

## Implicit conversions (value `from` used where `to` is wanted)

1. Equal types.
2. An integer converts without loss to a type of the same signedness and
   at least the same width. An unsigned integer can also convert to a
   strictly wider signed type.
3. `float(4)` widens to `float(8)`. An integer never becomes a float, nor a float an integer.
4. An integer literal (including a leading minus) fits any integer type that holds its value.
   The default `int` accepts −2⁶³ through 2⁶³−1. In a `u64` context all 64 bits of a
   nonnegative literal are preserved. Magnitudes above 2⁶⁴−1 are rejected before lowering.
   A float literal fits `float(4)` when finite and in range. A variable is never narrowed.
5. `&mut T` is accepted as `&T`. A string literal is accepted as `&str`.
   Calls can also insert borrows as described below.
6. An array or a shared or mutable reference to an array or typed buffer
   supplies a slice `[T]` with the same element type.
7. The literal `0` is a null `object`. Strings, named types, references,
   buffers and slices also fit `object`. An `object` can supply a buffer.
   Copy a C string with `p as str`.
8. A non-generic class fits a non-generic ancestor by reference or value,
   subject to the reference mutability rule.
9. Tuples of equal length fit when each element fits its counterpart.

## Operators

- Arithmetic `+ - * %` needs two numbers of one kind after rule 4; the result is the wider.
  `int` and `float` do not mix. `+` also joins two `str`.
- `/` is for floats, `//` for integers; `%` for integers and floats.
- Bit operators and shifts need integers. `and`, `or` and `not` require `bool` operands and produce `bool`.
- Comparisons `< <= > >=` need two numbers or two `str`; `== !=` need equal types, or an
  `object` against `0`. The result is `bool`.
- `-x` needs a number, `~x` an integer, `*r` a reference, `&x` / `&mut x` give a reference.

## Calls and members

- A call requires a function type. The argument count must match, and
  each argument must fit its parameter.
- `x.name` reads a field of the class or an ancestor. Construction, assignment,
  compound assignment and borrowing use that field's type. A method alone
  provides no field to read or write (E106).
- `x.name(args)` looks up the nearest method by the receiver's static type,
  even when a nearer class declares a field named `name`. An instance method
  receives `x` as `self`. Call static methods as `Class.name(args)`.
  The wrong receiver form gives E107. Check the method's explicit arguments
  for count (E103) and type (E100). A bad call cannot fall back to a same-named
  function-valued field. To call that field, first bind it to a local.
- Declare `mut self` to write receiver fields or call mutating methods on
  `self`. The intrinsic `x.assign("name", value)` requires two arguments,
  a literal field name and a value fitting that field after type substitution.
  A user-defined method named `assign` takes precedence over the intrinsic.
- A function returning `void` has no value: using it as an operand, an initializer or an
  argument is an error.
- Struct literals give each field of the class and its ancestors exactly once. The built-in
  `Error` literal permits an omitted `e` field and initializes it to a null pointer.
- `def f<T: Sized>(x: T)` accepts a type whose instance methods satisfy the interface.
  Parameter types and modes after `self`, return type and error effect must match after substitution.
  The compiler specializes calls using the concrete receiver. An interface is only a bound.
- Calls to C functions use the imported `.cfc` signature and C argument
  conversions, including the fixed parameter count for a variadic call.

For example, `ret` below stores a string and the call returns an integer.

```coffee
class Label:
    ret: str
    def ret(self, n: int) -> int:
        return len(self.ret) + n

def main() -> int:
    label = Label(ret="old")
    label.ret = "ok"
    return label.ret(40)
```

The [type tests](tests/test_member_names.cf) check the field type and method signature independently.
The [IR tests](../ir/tests/test_member_names.cf) exercise dispatch to the declaring
class, overrides, generic specialization and ownership of replaced fields.

### Parameter modes and implicit borrows

- A plain resource parameter such as `u: User` borrows for reading.
  `take u: User` receives ownership. Calling `save(u)` suffices to transfer
  a resource to a `take` parameter. `save(take u)` makes the move explicit.
  `take` is part of the function type, including `def(take User) -> int`.
- `mut u: User` borrows for writing. The caller may omit `&mut` in
  `rename(u, name)` or `inc(v.n)`. The prefix form supports numbers,
  booleans, strings, named types and buffers. For numbers and booleans the body
  uses the value directly, as in `def inc(mut n: int)` with `n += 1`.
- For a concrete reference parameter and a non-reference result, the
  checker can borrow a local or parameter name of the exact target type.
  Shared inference is limited to strings, integers, floats and booleans.
  Mutable inference also accepts writable field and index expressions.
  Assignment and `take` parameters do not insert these borrows.
- Low-level code can use `x: &mut T` with explicit `*x`, and form a
  mutable reference with `&mut value`. A store through `*x` requires a
  mutable reference to a non-handle type or a [string slot](../ir/MUT_STR.md).
  Shared `&T` references forbid aggregate field writes (E303).

In a `Ty.Fn` signature, `t.arg` returns the underlying type and `t.marked`
identifies a `take` parameter or a `mut self` receiver. Other `mut` parameters
use a mutable `Ty.Ref`. Preserve these distinctions for indirect calls.

## Destructors

An ordinary or generic class may define a non-generic `def __drop__(self) -> void`
with no arguments beyond the receiver and no `raises` effect. Omitting
`-> void` is valid. An invalid signature gives E110. Cleanup invokes the
method automatically. Each concrete receiver has its own hook. A generic
class can store an owned field of type `T`. The hook runs before releasing
that field with the corresponding concrete layout. Calling `g.__drop__()` directly gives E104.

`clone` gives E104 for a buffer or an instance with a destructor. The
destructor check follows base classes, fields, enum payloads, tuples,
arrays and buffer elements. The check tracks instantiated types along
each path and conservatively rejects copies beyond 128 distinct nested
named types. A named match binding needs a copy, while `_` needs none.
`buf_resize` copies retained elements, so it rejects elements that own
a value with a destructor. Generic bodies repeat these checks after
substitution. See the [resource contract tests](../ir/tests/test_resource_contract.cf).

[Portable resource classes](../ir/tests/portable-drop-plan.md) use the
same ownership and clone checks. Their sole destructor statement may
pass one direct `int` field to `cf_release_<Class>`. A client must define
that function with the C calling convention, one ordinary `int` parameter
and explicit `void` result. Missing bodies and incompatible bindings
give E115, including during incremental checking.

## Fallible functions

`raises E` declares one error class, either the built-in `Error` or a
subclass. The effect participates in function type identity and generic
substitution. `t.effect[sig]` is zero for an infallible function and the
global class row plus one otherwise, including for imported classes.

Each destination accepts only its declared class and subclasses. Check
the static type of a raised value or the declared effect of a call.
For example, a handler for `IOError` accepts `Missing of IOError`. A handler
for `Missing` cannot cover a call declared `raises IOError`, even if the
callee currently raises only `Missing`.

1. Inside `try`, the single `except E as err` handles the protected block.
   The binding has type `E`. The handler body runs under the outer error
   context, so it can raise again.
2. Outside a protected block, `@catch(h)` supplies a function-wide handler.
   For a function returning `R`, use a distinct, non-generic, infallible
   `def h(err: E) -> R` with one plain parameter. A signature mismatch
   gives E100. The decorated function cannot also declare `raises`.
   A handler may have its own `@catch`. A cycle in the chain gives E100.
3. Only the nearest handler is checked. A mismatch gives E113 even if an
   outer handler would accept the error. Inside a handler's protected
   region, `?` is optional and cannot bypass that handler.
4. Without a handler, a fallible call requires both `?` and a compatible
   `raises` clause on the caller. A direct `raise` needs a compatible
   declaration except in `main`, where it can terminate the process.
   Unhandled errors give E113. Invalid effect or catch types, `raises`
   on `main` or a `c def` export, and `?` on an infallible call give E114.

In a `raise` statement, `E(code)`, `E(message)` and `E(code, message)`
initialize the built-in error fields. If any class below `Error` in the
inheritance chain adds fields, use a complete field initializer instead.
See the [typed error tests](../ir/tests/test_typed_errors.cf).

## Statements

- `let x = e` takes the type of `e` (never `void`); `let x: T = e` needs `e` to fit `T`.
- Assignment needs the value to fit the target's type. `return e` fits the declared return type,
  a bare `return` needs `void`. Conditions of `if`/`while` are `bool`.
- `for i in a..b` has integer bounds. `for x in c` takes the element type of an array, slice,
  tuple of one type or `buf`.
- `match` patterns have the scrutinee's type; a variant pattern binds its payload types.

## Deliberately not here

Move analysis, loan lifetimes, cleanup generation, integer overflow and
bounds checks use the typed tree in later stages.
