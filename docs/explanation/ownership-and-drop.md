<a id="所有权与释放是怎么落到代码上的"></a>

# How Coffee turns ownership into cleanup code

[简体中文](ownership-and-drop.zh-CN.md)

Class instances, strings (`str`), buffers (`buf`) and enums with payloads
each have one owner. Coffee releases the resource when its owner leaves
scope. Moving a resource transfers that responsibility. Cloning it creates
an independent value with its own owner.

For a string `a`, the initializer determines what happens to the original.

- `let b = clone a` makes a copy. You can keep using `a`.
- `let b = take a` moves the string into `b`. You must assign a new value
  to `a` before reading it again.
- `let b = a` moves the string implicitly if no subsequent path uses `a`
  again. If a later use is possible, the compiler rejects the move.

Scalars normally copy. An explicit `take` makes even a scalar variable
unavailable. Reading it before reassignment gives E300.

The [ownership rules](../../coffee/own/RULES.md) define when a value can
move. The [storage table](../../coffee/types/STORAGE.md) describes how to
represent, drop and clone each type. The compiler uses both to decide
where to emit cleanup code and what that code must do.

<a id="调用时谁拥有资源"></a>

## Who owns an argument after a call?

The [parameter declaration](../../SYNTAX.md#parameters-and-borrowing)
determines who owns the resource after the call. A plain resource
parameter borrows its argument even on the caller's last use of it.

| Parameter | Call | Effect |
| --- | --- | --- |
| `u: User` | `show(u)` | The callee borrows `u` for reading. The caller keeps ownership. |
| `mut u: User` | `rename(u, name)` | The callee can modify `u`. The caller owns the updated object. |
| `take u: User` | `save(u)` | The callee takes ownership. The caller's binding becomes unavailable. |

A method borrows `self` for reading by default. Declare `mut self` to
write fields or call another mutating method. You cannot move a borrowed
resource into a field, return it by value, pass it to a `take` parameter
or release it with `del`. Use `clone` if you need an independent copy
and the type supports cloning.

For a function declared as `def inc(mut x: int):`, pass a writable
location such as `inc(n)` or `inc(v.n)`. You can also write `inc(&mut n)`
or pass an existing mutable reference. With an explicit reference
parameter such as `x: &mut int`, the function reads and writes through
`*x`. A shared reference `&T` permits only reads, including access to
nested fields and buffer elements.

Where [the rules allow you to omit `&`](../../SYNTAX.md#borrowing-strings),
the type checker inserts the shared borrow first. The ownership checker
then tracks which borrows are live along each path through the control-flow
graph. It packs 60 borrow flags into each word and adds words as needed.
Borrowing the same object for both reading and writing in one call gives
E401.

<a id="释放点在编译期就确定"></a>

## How the compiler places releases

The compiler uses ownership and control flow to place releases at compile
time. This requires no garbage collector, reference counts or type tags in
allocation headers. When the compiler knows the object's layout, it can
record the allocation size on a `Free` instruction in the intermediate
representation (IR).

[Before machine code generation](../../coffee/ir/src/legalize.cf), the
compiler turns the remaining `Alloc` and `Free` instructions into calls to
`malloc` and `free`. Only the address goes to `free`. In a static build,
the [bundled runtime](target-runtime.md) supplies that function.

<a id="drop-标志"></a>

## Drop flags

A variable can still own a resource on one path and have given it up on
another. Consider a function that calls the `save` function above.

```coffee
def finish(take u: User, persist: bool):
    if persist:
        save(u)
```

If `persist` is true, `save` takes ownership of `u`. If it's false,
`finish` must drop `u` on return. A *drop flag* records whether `u` still owns the value.

When lowering the function to IR, the compiler gives each owning variable
a flag. Binding a value sets the flag to 1. Moving or dropping the value
clears it to 0. At scope exit, on `return`, `break` or `del`, and before
reassignment, cleanup releases the old value only if its flag is set.
Flags are ordinary variables in static single assignment (SSA) form.
The compiler can eliminate the test when it knows the flag's value.

<a id="错误路径"></a>

## Cleanup on error paths

A function that declares `raises E` gets a hidden final pointer parameter.
`E` can be `Error` or a subclass. The caller initializes a stack slot to
null and passes its address. After the call, the caller checks the slot.

- If the slot is still null, the caller uses the ordinary return value.
- If it holds an error object, the caller branches to the handler or
  passes the error to its own caller.

Other functions keep their usual calling convention. The generated
branches handle cleanup without runtime stack unwinding.

A call can fail partway through constructing an object or evaluating
an argument list. The compiler tracks each resource from the time an
expression produces it until ownership transfers. The failure branch drops those
resources and frees any partially initialized allocation.

A local handler takes ownership of the caught error. Cleanup runs only
for the scopes that control leaves on the way to the handler. The
ownership checker tracks moves on both success and failure paths so the
handler cannot release a value that has already changed hands.

<a id="胶水函数"></a>

## Generated drop and clone functions

The compiler generates helper functions called *glue* as needed.
In `drop.N` and `clone.N`, `N` identifies the type.

- For a class instance, cleanup calls each defined `__drop__` method,
  starting with the most derived class and working up to the base class.
  It then drops the owned fields and frees the instance.
- For an enum, the tag selects the active variant. Only that variant's
  fields participate in cleanup or cloning.
- For arrays and tuples, the compiler handles owned elements individually.

At scope exit, Coffee drops the remaining owners in reverse declaration
order. A [`with` binding](../../SYNTAX.md#automatic-cleanup-and-with)
must stay available for cleanup on normal exit, early return and error.
You cannot move it, rebind it or use `del` to drop it early.

The compiler [rejects `clone`](../../coffee/types/RULES.md#destructors)
for a value with a destructor or an aggregate that owns such a value.
The same restriction applies to `buf_resize` because it copies the
elements it retains.

Cloning a class with a `buf<T>` field allocates a new buffer.
`buf_resize` also allocates a new block and keeps the first
`min(old_length, new_length)` elements. Both operations copy numbers in
bulk and clone resources such as strings and class instances one at a time.
They skip unwritten slots that contain null pointers. Dropping a buffer
releases its owned elements before freeing the block. Applying `clone`
directly to a buffer is a type error.

Putting a resource variable into a class, tuple or array literal moves
it. Reading or deleting the original variable afterward is an error.
Clone it explicitly if you need two copies. If the source of a clone or
resize is a temporary, Coffee drops it at the end of the statement.
If you access the source by dereferencing a reference, its original
owner keeps it.

For a class with no owned fields and no destructor anywhere in its
inheritance chain, cleanup needs only `free`. The compiler can emit a
single sized `Free` instruction, which makes it easier to move the
allocation onto the stack.

<a id="长链不会占满栈"></a>

## Dropping long lists in a loop

Recursive cleanup can use one stack frame per node. The
[IR lowering code](../../coffee/ir/src/lower.cf) generates a loop for
two common list shapes.

- **An enum refers to itself.** For each variant, the loop follows the
  last field whose type is the enum itself. It saves the next pointer,
  drops the other owned fields and frees the current node before
  continuing.
- **A class links to another instance through an enum.** For example,
  class `L` has a final owned field `next: Option`, and `Option` has a
  variant `Some(L)`. The loop follows each `Some(L)` to the next node.

The [deep structure tests](../../coffee/ir/tests/test_deep.cf) include
building and dropping a list of one million nodes. Dropping a left-skewed
tree or following a cycle of three or more types can still use recursion.
Cloning a long list is also recursive.

<a id="栈分配"></a>

## When an allocation can live on the stack

A pointer into a stack frame becomes invalid when the function returns.
Coffee keeps an allocation on the heap whenever it cannot prove that
the pointer stays within the frame. Two passes look for opportunities to
replace a heap allocation (`alloc`) with a stack slot (`slot`).

**Within one basic block**, [`stack_alloc`](../../coffee/ir/src/opt_own.cf)
looks for an allocation of up to 4,096 bytes and a matching `free` in the
same block. Between them, `Field` and `Index` may derive addresses, and
`Load` and `Store` may access memory through those addresses. Passing the
pointer to a function, storing the pointer itself, returning it or using
it in another block rules out this optimization. On success, the pass
removes the `free`.

**Across basic blocks**, [`escape_alloc`](../../coffee/ir/src/modopt.cf)
tracks the pointer and all addresses derived through `Field` and `Index`.
It also permits comparisons and calls when the compiler can prove
that the callee never retains the pointer. Passing a pointer as a block
argument, storing it, returning it or using it in an unrecognized
operation counts as an escape.

The optimizer processes callees before callers. As it finishes each
function, `param_summary` records the result in `Lib.f_nc`. For parameter
positions 0 through 39, a set bit `q` means pointer parameter `q` does
not escape. Bit 40 marks a special case for drop glue. The function may
release parameter 0 without otherwise letting the pointer escape.

This lets the optimizer turn a qualifying `drop` into a call and inline
the glue. The glue can still release owned fields. Once the object lives
in a stack slot, the optimizer removes the `free` for the object itself.
If the optimizer cannot inline the drop, the object stays on the heap.
This pass considers up to 512 bytes per object and 4,096 bytes of
candidates per function.

<a id="被放弃的做法"></a>

## Why Coffee optimizes allocations in its own IR

The original design routed allocations through a runtime function with
LLVM allocation attributes. LLVM needed to recognize those attributes
to eliminate allocations that did not escape. Coffee's IR already has
dedicated instructions for allocation and release. Optimizing them here
lets both backends benefit and removes the dependency on LLVM's handling
of those attributes.

<a id="还没做的"></a>

## Remaining work

A general solution for recursive drops would use an explicit work stack
to keep track of values awaiting cleanup. Coffee currently handles only
the list shapes described above with loops.

<a id="相关"></a>

## See also

- [IR instruction reference](../reference/ir.md)
- [Original design for the memory system and bytecode](https://github.com/nostalgiatan/coffee/blob/0b888a57f230a9f639a94f7155e855bb46ba3d5d/docs/superpowers/specs/2026-11-04-memory-system-and-bytecode.md)
