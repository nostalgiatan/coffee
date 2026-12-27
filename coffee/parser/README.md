# coffee/parser

The second-generation Coffee compiler is self-hosted. Its parser, written
in Coffee, builds a syntax tree from the token table produced by `coffee/lexer`.

The [incremental driver](../driver/src/incr_parse.cf) can skip the bodies of
validated top-level functions and direct methods of plain classes while
keeping the original token ranges. It shares the suite boundary check
with the [short-tree experiment](src/short_ast.cf).
Reopening individual bodies remains an [experiment](../../docs/architecture/short-ast.md)
with separate [comparisons](tests/test_short_ast.cf) and a [benchmark](tools/bench_short.cf).
See [node capacity](NODE_CAPACITY.md) for allocation costs and limits.

[Coroutine lowering](src/coroutine.cf) assigns a state to each standalone
`await` and expands the function before name resolution. A resume cursor
skips completed branches and re-enters loops at the suspended statement.
A suspending `match` records its chosen arm. Re-entry skips evaluation of
the subject and guards. Pattern bindings are rejected in that match.
See the [async reference](../../docs/reference/async.md) for frame types and scheduling.

### Suspending inside `try` and `except`

An async function can wait in the protected body and in its handler.
Make the handler's first wait a direct statement. Save any needed
error data in eligible locals before that wait.

```coffee
from std.tasks import Task, yield_now

async def read_code(mut task: Task) -> int:
    try:
        await yield_now()
        if task.value < 0:
            raise Error(7, "negative input")
        return task.value
    except Error as err:
        let code: int = err.code
        await yield_now()
        return code
```

The parser keeps the original `try` and lowers its body in place. Each
resume in the protected body reinstalls the handler. A call
that throws while constructing a wait reaches the handler before any
suspension. An error raised after resumption also reaches that handler.
Both paths unwind the protected scope before the handler starts. An
enclosing `with` owner stays live.

The cursor selects the original `try` on entry and for its protected
waits. Only a caught error runs the handler through its first wait,
including request evaluation and frame saves. Later handler states
select a separate branch that restores the locals and continues after
the wait. Errors from either part of the handler reach the outer
handler. The caught binding goes out of scope at suspension. Reusing
its name in the continuation is rejected before name resolution,
including in interpolations. A nested first wait is rejected because
that path could skip the wait and still need the caught binding.

Cancellation releases saved owners without entering a handler. Wait
registration and `task.fail` are processed by the scheduler after the
step returns, so their errors reach `tick` or `run`.

See the [parser checks](tests/test_async_try.cf), the
[handler resource test](../../library/std/tests/test_async_handler.cf) and the
[task group test](../../library/std/tests/test_async_group_resources.cf).
The latter checks child cleanup before parent cleanup, nested rethrow,
and reuse of a released frame slot by a different owner type.

```bash
work/coffee2 library/std/tests/test_async_handler.cf -I library -j 1 --verify --no-cc -o work/test_async_handler
work/test_async_handler
work/coffee2 library/std/tests/test_async_group_resources.cf -I library -j 1 --verify -o work/test_async_group_resources
work/test_async_group_resources
```

### Owned classes across `await`

Declare the class and its field types before the task. A custom
`__drop__` hook is optional. The parser computes each class's storage
requirements once per task. It accepts numeric fields, booleans, strings,
previously checked classes and mixed layers of typed buffers and fixed
arrays. Literal extents and previously declared owning aliases keep their
full shape. See [nested containers](../../library/std/tests/test_async_container_shapes.cf)
and [classes without hooks](../../library/std/tests/test_async_plain_frame.cf).
For [generic instances](../../library/std/tests/test_async_generic_owner.cf),
the parser checks every actual argument and the template's other fields.
Classes with borrowed fields, raw `buf`, `object`, inheritance and cycles
are rejected.

For a [resumable reference](../../library/std/tests/test_async_places.cf),
the planner follows aliases and reborrows back to a saved owner before
choosing slots. It keeps loans live through request evaluation and
rebuilds references in declaration order after restoring owners.
[Overlap and move checks](../ir/tests/test_async_places.cf) still apply.

For [indexed borrows](tests/test_async_index.cf), `capture_indices` wraps
each nonliteral index in place, preserving evaluation order and the
container loan. Each captured integer uses one `save_int`/`load_int`
slot. Literal indices are copied directly. Resume rebuilds only live
[element references](../../library/std/tests/test_async_index.cf) using
the original indices, even if an index variable has changed.

For a [call returning a reference](../../library/std/tests/test_async_projection.cf),
`coroutine_projection` keeps the call at the binding and builds a separate
path for resume. It needs an earlier, unambiguous direct function or
method with an explicit reference result and a named local owner as the
first argument or receiver. Only assignments and expression statements
may precede the final return. The root parameter must stay bound.
The return must identify that parameter or a fixed field path from it.
For example, `&p.lookup().n` can resume as `&p.item.n` if `lookup` returns
`&self.item`. Branching returns and `&p.lookup()[i]` are unsupported.

A direct constructor, an earlier non-generic, non-throwing factory with
an explicit result, or a [value match](../../library/std/tests/test_async_match_value.cf)
whose arms all construct the same class can supply the owner. A pattern's
constructor and field names introduce no bindings. [Resumable branches and loops](../../library/std/tests/test_async_owner_resume.cf)
can replace the live owner with another instance of that class.

The entire object occupies one frame slot. Resuming clears the slot.
Completion, early return and cancellation use ordinary class cleanup.
The class hook runs before its fields, which drop in declaration order.
Buffer and fixed array elements drop in increasing index order at each
level. A row drops completely before the next row starts. Empty buffer
slots are skipped. The scheduler releases occupied frame slots in reverse
order.

See the [field checks](tests/test_async_owner_fields.cf),
[one-slot cleanup test](../ir/tests/test_async_owner.cf),
[scoped arrays in a loop](../../library/std/tests/test_async_array_fields.cf) and
[parent and child tasks](../../library/std/tests/test_async_owner_fields.cf).

### Standalone buffers and fixed arrays across `await`

```coffee
async def count(mut task: Task) -> int:
    let bytes = new_buf(u8, 3)
    let weights: [int] = [4, 7]
    bytes[2] = u8(5)
    await yield_now()
    weights[0] += 1
    return weights[0] + int(bytes[2])
```

A direct call to an earlier, non-generic, non-throwing factory can return
a fixed array or a typed buffer. For example, both `let row = pair(1)` and
`let row: [Ticket; 2] = pair(1)` work with `def pair(n: int) -> [Ticket; 2]`.
An inferred local keeps the complete result type. An explicit annotation
must match every extent and container layer after resolving checked aliases. A `with pair(1) as row` binding also keeps the full type.

Use literal extents and the same element types as for owned fields. Results
such as `[[Ticket; 2]; 1]` and `buf<[[Ticket; 1]; 2]>` retain all dimensions.
A factory can return a previously declared owning alias. A direct `new_buf(T, n)` in the
task requires a single supported element name. Returning a slice or a
reference, even to a fixed array, cannot establish ownership.

A local declared as `[T]` with a simple element type must start with a
fresh array literal. Its private backing field is `[T; N]`,
where `N` is the number of elements. An explicit `[T; N]` with a literal
extent keeps the declared field type so a length or element mismatch still
fails during type checking. Fixed-array rules apply to that field,
including the restriction on replacing resource elements. A reference
to an element can cross a wait. A slice, subrange or reference to the
whole standalone container cannot.

The parser puts the backing storage in a private class and rewrites uses
to access its field. This costs one class allocation per live declaration.
Each suspension transfers the same class handle through `save_owner`.
Restoring clears the slot through `load_owner`. Normal scope exit and the
cancellation callback use the same field cleanup. Rebinding and shadowing
are rejected. A direct `del` targets the owner, so ordinary ownership checks
still detect a second deletion. A `with` binding keeps its scoped restrictions.

The [buffer cases](tests/test_async_buffer.cf) and [factory cases](tests/test_async_factory.cf)
run with the parser package.
The [ownership cases](../ir/tests/test_async_buffer_errors.cf) also need the IR test
include paths. Compile the [scheduler fixture](../../library/std/tests/test_async_buffer_lifetime.cf)
with the rebuilt driver and `-I library`. It checks completion, early exit,
cancellation at both waits, failed wait registration and slot reuse.
The [nested frame test](../../library/std/tests/test_async_nested_frames.cf)
checks a grid, a buffer field, a factory result and a fixed array literal
in the same task. The [factory frame test](../../library/std/tests/test_async_factory_frames.cf)
checks acquisition counts, mutations, drop order, both cancellation points,
invalid timeouts, failed reactor registration and reuse of a scoped slot.
Run both from the repository root with the rebuilt driver.

```bash
work/coffee2 library/std/tests/test_async_nested_frames.cf -I library -j 1 --verify -o work/test_async_nested_frames
work/test_async_nested_frames
work/coffee2 library/std/tests/test_async_factory_frames.cf -I library -j 1 --verify -o work/test_async_factory_frames
work/test_async_factory_frames
```

## API

```coffee
from parser import *

def main() -> int:
    let a = parse("def add(a: int, b: int) -> int:\n    return a + b\n")
    return a.err_count
```

Start at `a.root` (`Program`). For node `n`, `kind[n]` identifies the node,
`child[n]` and `next[n]` give its first child and next sibling (`-1` for none),
and `pa[n]` through `pd[n]` hold node IDs, tokens or flags. The token range is
`[tok[n], end[n])`. Inspect `err_code[i]` and `err_tok[i]` for each error.

The tree is a table of `buf<int>` columns, not a pointer graph, so building it allocates
only when a column grows. `src/ast.cf` lists the node kinds (`enum Nk`), what each payload
column means for each kind, and the error codes (`enum Ec`). Types are not parsed into
trees: a `TypeRef` node covers the tokens of the type.

The AST owns a `buf<u8>` copy of the source plus a zero sentinel. Use
`byte_at(i)` for an integer byte or zero outside the source. The original
`buf<int>` is available for lexing f-string expressions when `new_ast`
receives ownership of the source. `parse_program` releases it on completion,
including after error recovery. The driver keeps the flattened source for
specialization and uses `packed_ast` to avoid a second wide buffer. In this
path and in appended declarations, only the bytes of each interpolated
expression are widened. Token offsets and columns refer to the original text.
Each FStr stores its
interpolation token range in `[pa, pb)` for incremental dependency tracking.
See [source byte tests](tests/test_source_bytes.cf).

## What it does

- Use `mut x: T` and `mut self` for mutable parameters and receivers, `take x: T`
  for ownership transfer, and `&mut value` and `&mut T` for explicit mutable references.
- [The driver](../driver/MODULES.md) resolves Coffee imports before parsing a
  compiled program. C imports such as `from libc import write of c` remain in the text.
- The parser uses recursive descent with precedence climbing. It groups `not a == b and c` as `(not (a == b)) and c`.
- `->` introduces the result of a `def` or a `match` arm. `@catch(handler)` goes on its own line before a function.
- The parser recognizes `raises Error` after an explicit result type, `try:` paired with
  `except Error as err:`, and `?` immediately after a call's closing parenthesis.
  The error name can also name a specific error type.
  The three contextual keywords remain available as ordinary names elsewhere.
- Never aborts: a malformed construct records an error (kind, token) and the parser
  resynchronises at the next statement. A nesting deeper than 200 records one `TooDeep`
  error and ends the parse instead of overflowing the stack.
- `c` is an ordinary name except in `c def` and after `of`.
- `>>` closes two type argument lists (`List<List<int>>`).

The parser handles expressions inside f-strings. Semantic checks run in the next stage.

## Layout

| file | role |
| --- | --- |
| `src/ast.cf` | `enum Nk`, `enum Ec`, payload documentation |
| `src/parser.cf` | class `Ast`, `parse` |
| `src/tree_shape.cf` | compact text form of a tree (`shape`, `miss_parse`, `miss_error`) |
| `src/tree_dump.cf` | printers for debugging |
| `tests/test_*.cf` | one program per area; each exits with its number of failed checks |
| [Corpus checker](../driver/tools/corpus.md) | `--stage parser` parses each entry and its imports |

The shape form prints one letter per node (see `node_char`) and its operands in
parentheses: `1 + 2 * 3` is `P(;([+](i[*](ii))))`.
It uses `H` for `Raises`, `J` for `Try`, and `k?` for calls marked for propagation.
See the [phase 4 report](PHASE4.md) for AST fields and targeted test results.
The [phase 5 report](PHASE5.md) covers parameter modes, named construction,
explicit call types, scoped bindings and the plain assignment flag.

## Running

After [bootstrap](../driver/README.md#bootstrap-on-linux), start at the repository root.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/parser && tea test --compiler "$W/coffee2" -j 1)
```

`tea test` gets `../lexer/src` and `src` from `[test] include` in `coffee.toml`.
See the [corpus examples](../driver/tools/corpus.md)
for a parse-only pass over the lexer and parser sources.
