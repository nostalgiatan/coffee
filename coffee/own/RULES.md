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

## Moves

A *consuming* position takes a value: the initializer of `let`, the right side of `=`, a
by-value argument, a `return` value, and elements of class, tuple and array
literals. A `for` iterable or `match` scrutinee is only read. The type checker inserts
shared borrows at eligible calls before this stage, as described in [the type rules](../types/RULES.md).

1. Consuming a resource variable `a` **moves** it when `a` is not used again on any path from
   there (it is dead afterwards). That is the implicit move; the source is gone.
2. If a later use is possible, an implicit resource move fails with E302. Use
   `let b = clone a` to keep `a` when its type supports cloning.
3. Using a variable that may have been moved is E300; one that may have been dropped by `del`
   is E301. "May" means on some path: a move in one branch of an `if` poisons the join.
4. `let a = ...` or `a = ...` makes the variable live again, whatever it was.
5. A resource cannot be moved out of a place: `p.name`, `a[i]` and `*r` in a consuming position
   are E302, even when the assignment target has the same spelling. `clone p.name` and
   `&p.name` are fine; so is any copy-type field.
6. `del a` drops early; `a` must be live and not borrowed, and is dropped afterwards.
7. `clone` of a `buf` is an error (storage says `never`); `copy` and `clean` are errors.

`let b = take a` explicitly moves `a` into `b`. `take` requires a consuming position
and the name of a local or by-value parameter. References, globals, fields, indexed
or dereferenced places and temporaries are excluded. Even a scalar that would
normally copy becomes unavailable. Reading it before reassignment is E300.

Moving a resource into an aggregate consumes it. A subsequent `del` of the old
variable is E300 until a new value is assigned to that variable.

At the end of a variable's scope the result records whether it is still owned on every path
(drop it), on none (nothing to do) or on some (it needs a drop flag).

## Errors and scope exits

The checker follows the typed callee of each call. A valid `Ty.Fn` with
`t.effect[sig] == 1` adds a failure edge after the arguments have been
evaluated, before the result is bound or the enclosing expression continues.
This includes calls without `?` inside `try`. A plain call adds no failure
edge. `Nk.Raises` describes the function signature and introduces no binding.

`raise` consumes its operand and has only an error exit. An error ends
statement loans and unwinds to the nearest enclosing handler, or exits
the function if none is in scope. Only the successful path continues past
a propagating call. Each handler sees the moves and drops that preceded
each possible failure. Reraising in a handler goes to the outer handler.

`except Error as err` binds an owned `Error` within that handler. Its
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
existing reborrow attached to its original storage.

1. `&place` and `mut place` start loans. Evaluating a reference argument
   also keeps its loans active through the statement. Assignment reads
   the old binding before replacing it, including in `r = relay(r)`.
2. Creating a new loan checks the loans still held in scope. Overlapping
   loans may coexist only if shared. Conflicting borrows and simultaneous
   reference arguments with a common origin and a mutable parameter give
   E401. This includes aliases forwarded through nested calls.
3. Reads, writes and scope exits use liveness. Moving, dropping or writing
   borrowed storage, reading mutably borrowed storage, or writing through
   a mutable reference while another live name holds the same loan gives
   E303. A borrow of a moved or dropped variable is a use (E300 or E301).
4. E400 covers returning a borrow of local or by-value parameter storage,
   retaining a borrow of a temporary, and keeping a reference live past
   the owner's scope. An outer binding overwritten before its next read
   can safely outlive the old loan. Storing a local or input loan in a
   global reference binding also gives E400.

## Reference results

Functions and methods with explicit reference result types use the same
graph to infer which inputs can reach a return. The analysis includes
aliases, reassignment, reachable branches, error handlers, final expressions
and tail `match` arms. Input sets grow to a fixed point so declaration order
and recursive forwarding do not change the answer. At a known call only
the selected inputs contribute to its result. For example, if `first(p, q)`
returns an alias of `p`, `return first(input, &local)` can safely return
`input`. Borrowing a local for a call that returns a scalar ends with the
statement.

## Limits

Indirect calls and unavailable bodies conservatively retain possible
reference inputs. Input positions from 60 onward are conservatively
included. Summaries describe input positions, without field paths or
correlations between branches. An indexed place overlaps every index.
The checker does not model arbitrary references stored inside aggregates,
raw pointer round trips, or captured loans. Shared class field write
policy and generated cleanup code belong to other stages.
