# Ownership rules

The checker reads the typed tree of `coffee/types` and the
[storage table](../types/STORAGE.md). A variable is a *resource* when its type is
`move`, a *value* when it is `copy`, a *reference* when it is `borrow`.

## Method: a graph and three analyses

Each function body is lowered to a control-flow graph of small events (define, use, consume,
borrow, drop). Edges represent branches, loops, jumps, returns and error paths.
Three dataflow analyses run on this graph.

- **Liveness** (backwards): is a variable used again on some path from here?
- **Move state** (forwards): may a variable be moved or dropped here?
- **Loans** (forwards, with liveness): which borrows may a reference hold, and are they used?

The forward solve starts at entry and unions possible states at each reachable
join. It runs until no entry state grows. This preserves moves on individual
error paths even when the success path reinitializes the variable.

## Calls and ownership

For a resource such as a class instance, the signature determines what the
callee may do. The [type checker](../types/RULES.md) inserts eligible borrows
before the ownership pass.

| Parameter | Example call | Ownership |
| --- | --- | --- |
| `u: User` | `show(u)` | Read the caller's resource. Even the last call leaves ownership with the caller. |
| `mut u: User` | `rename(u, name)` | Borrow writable storage. The caller sees the changes and still owns `u`. |
| `take u: User` | `save(u)` | Transfer ownership to the callee. The same rule applies through `def(take User) -> int`. |

A plain resource parameter like `u: User` cannot be moved, returned by value,
rebound or dropped (E302). Writing its fields, calling a mutating method on it or
passing it for mutable access gives E303. A method borrows its receiver.
Only `mut self` can write receiver fields or call another mutating method
on `self`. Neither receiver form transfers ownership.

## Moves

Consuming positions include an initializer, the right side of an assignment,
a `take` argument, an enum payload, a return or raise operand and the elements
of class, tuple and array literals. A `for` iterable or `match` scrutinee is
only read.

1. Consuming a resource variable `a` **moves** it when `a` is not used again on any path from
   there (it is dead afterwards). That is the implicit move; the source is gone.
2. If a later use is possible, an implicit resource move fails with E302. Use
   `let b = clone a` to keep `a` when its type supports cloning.
3. Using a variable that may have been moved is E300; one that may have been dropped by `del`
   is E301. "May" means on some path: a move in one branch of an `if` poisons the join.
4. `let a = ...` or `a = ...` makes the variable live again, whatever it was.
5. A resource cannot be moved out of a place: `p.name`, `a[i]` and `*r` in a consuming position
   are E302, even when the assignment target has the same spelling. Borrow with
   `&p.name` or use `clone p.name` if the field supports cloning. Copy fields can be read by value.
6. `del a` drops early; `a` must be live and not borrowed, and is dropped afterwards.
7. `clone` rejects buffers and resources with destructors as described below.
   `copy` and `clean` are ordinary identifiers.

`let b = take a` explicitly moves `a` into `b`. `take` requires a consuming position
and the name of an owned local or owned parameter. References, globals, fields, indexed
or dereferenced places and temporaries are excluded. Even a scalar that would
normally copy becomes unavailable. Reading it before reassignment is E300.

The [JSON decoder](../driver/JSON_DECODE.md) illustrates the distinction.
It reads fields through `&text`, then constructs
`Endpoint(host=take v0, port=v1)`. This moves the string and copies
the integer. A subsequent `del v0` would give E300.

## Cleanup

An owned instance can define `__drop__(self)` for automatic cleanup. The
[signature and clone restrictions](../types/RULES.md#destructors) are checked
before ownership analysis. Cleanup runs the derived class hook before base
hooks and then releases owned fields. A move transfers cleanup to the new
owner. An early `del` leaves no second drop at scope exit.

`with Guard(n=2) as b:` binds an owned resource for the block. It must stay
there for cleanup. Moving it (including a return or a `take` argument),
rebinding it or using `del b` gives E302. Normal exit, early return and
error unwinding release live owners in reverse declaration order.

At the end of a variable's scope the result records whether it is still owned on every path
(drop it), on none (nothing to do) or on some (it needs a drop flag).

## Errors and scope exits

The checker follows the typed callee of each call. A valid `Ty.Fn` with
`t.effect[sig] > 0` adds a failure edge after the arguments have been
evaluated, before the result is bound or the enclosing expression continues.
This includes calls without `?` inside `try`. An infallible call adds no failure
edge. `Nk.Raises` describes the function signature and introduces no binding.

`raise` consumes its operand and has only an error exit. An error ends
statement loans and unwinds to the single nearest handler, or exits
the function if none is in scope. The type checker has already verified
that the destination accepts the error class. There is no search for
another matching handler. Only the successful path continues past
a propagating call. Each handler sees the moves and drops that preceded
each possible failure. Reraising in a handler goes to the outer handler.

`except E as err` binds an owned value of the declared class `E` within that handler. Its
declaration for `exit_of` is the `Nk.Try` node. A value of 1 means still
owned, 2 means moved or dropped, and 3 means path-dependent. The same
scope-exit checks run on normal fallthrough, jumps and error edges.

## Borrows

A place is a variable, a field path `p.x.y`, or an index `a[i]`. Two places overlap when one is
a prefix of the other; different fields do not overlap; an index overlaps any other index.

Each reference holds a set of loans stored in words of 60 bits. The solver
keeps the words together so that a reborrow can have a parent in another
word. A reference parameter or receiver starts with a distinct input
origin. A field, index or dereference borrowed through a reference records
the possible parents at that point. Rebinding the parent later leaves the
existing reborrow attached to its original storage. For a nested mutable
string reference, track the complete [member path](tests/test_nested_reborrow.cf).
Replacing the inner record changes the origin of subsequent reborrows.
An unrelated sibling field keeps its own origin.

1. `&place` and `&mut place` start loans. Evaluating a reference argument
   also keeps its loans active through the statement. Assignment reads
   the old binding before replacing it, including in `r = relay(r)`.
2. Creating a new loan checks the loans still held in scope. Overlapping
   loans may coexist only if shared. Conflicting borrows and simultaneous
   reference arguments with a common origin and a mutable parameter give
   E401. This includes aliases forwarded through nested calls and passing
   `both(u, u)` to `both(u: User, mut v: User)`.
3. Reads, writes and scope exits use liveness. Moving, dropping or writing
   borrowed storage, reading mutably borrowed storage, or writing through
   a mutable reference while another live name holds the same loan gives
   E303. A borrow of a moved or dropped variable is a use (E300 or E301).
4. E400 covers returning a borrow of local or by-value parameter storage,
   retaining a borrow of a temporary, and keeping a reference live past
   the owner's scope. An outer binding overwritten before its next read
   can safely outlive the old loan. Storing a local or input loan in a
   global reference binding also gives E400.

Shared references are read-only, including parameters, local aliases,
references returned by calls and fields containing references. Writing a
field or buffer element, or invoking a mutating method through a shared
reference gives E303. Use `mut p: User` or `p: &mut User` for writable access.
Rebinding a local reference replaces its loan. See the
[shared access tests](../ir/tests/test_shared_access.cf).

## Reference results

Functions and methods with a result type that can carry a reference use
the same graph to infer which inputs can reach a return. The analysis includes
aliases, reassignment, reachable branches, error handlers, final expressions
and tail `match` arms. Input sets grow to a fixed point so declaration order
and recursive forwarding do not change the answer. At a known call only
the selected inputs contribute to its result. For example, if `first(p, q)`
returns an alias of `p`, `return first(input, &local)` can safely return
`input`. Borrowing a local for a call that returns a scalar ends with the
statement.

With [prevalidated summaries](README.md#reusing-checked-functions), the
checker first recomputes which classes can carry references from the current
field types. It installs all restored input sets before iterating. The other
eligible functions start with empty sets, including callers whose previous
sets have been invalidated. A method call uses its defining class to select
the summary. A detached function keeps its typed signature. Any nested
functions left untyped by detaching the body are ignored.

## References inside values

The [escape tests](tests/test_escape.cf) cover a local reference passed
through a class field, tuple, array, return value or cast to `object` and
back. Each tracked local class field has its own set of possible loans.
Assigning a direct field replaces its old set. A read of the whole instance
keeps the union live. Nested projections and indices conservatively combine
possible sources. A local reference returned inside a container is E400.

## Limits

Indirect calls and unavailable bodies without a validated summary retain
all possible reference inputs. Input positions from 60 onward are always
included. Summaries describe input positions, without field paths or
correlations between branches. An indexed place overlaps every index.
The analysis does not track arbitrary pointer arithmetic, integer conversions,
foreign storage, closures or every path through generic and aliased containers.
IR lowering emits the cleanup
code. See the [resource contract tests](../ir/tests/test_resource_contract.cf)
for diagnostics and cleanup order.
