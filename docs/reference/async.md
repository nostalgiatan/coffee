# Async functions and `std.tasks`

[简体中文](async.zh-CN.md)

An `async def` runs until it reaches an `await` or returns an integer.
The [scheduler](../../library/std/src/tasks.cf) gives each ready task a turn.
Keep each step short because a blocking call delays every other task on
that scheduler.

On macOS the [Darwin reactor](../../library/std/src/platform/macos/net_host.cf)
uses libSystem `poll` for task waits. The [timer test](../../library/std/tests/test_reactor_timer.cf)
requires no open socket. [TCP waits](../../library/std/tests/test_tcp_loopback.cf) use the same `std.net` API on macOS, Linux and Windows.

## Keeping an imported owner alive

A static client can hold an imported owner across `await`. Import the
class and any forwarding function explicitly before the task. Either
can use an [`as` alias](../../coffee/ir/tests/portable/client/frame_alias_client.cf).
The binding still names the original export. The checked CFL2 directory establishes ownership for ordinary classes
and identifies release hooks on the class or its nested fields. A plain C declaration,
a borrowed argument or a missing class import cannot establish ownership.

```coffee
from frame_fields import Ticket, Bundle, forward, complete of c
from std.tasks import Task, yield_now

async def worker(mut task: Task) -> int:
    let pair = forward(acquire(task.value))
    await yield_now()
    return complete(pair)
```

The [full client](../../coffee/ir/tests/portable/client/frame_client.cf)
supplies `acquire` and the release binding for
[Ticket](../../coffee/ir/tests/portable/frame_fields.cf). Completion moves
the bundle into the library. Cancellation, failure to schedule and task
destruction each release any owner still in the frame exactly once.

## Run two tasks

Create `work/` at the repository root and save this as `work/answer.cf`.
The first task saves its input, yields, then adds 12. The second waits
for the first task's result.

```coffee
from std import println, eprintln
from std.tasks import Task, Scheduler, yield_now, join_task

async def add(mut task: Task) -> int:
    let n: int = task.value
    let extra = 12
    task.text = f"input {n}"
    await yield_now()
    println(task.text)
    return n + extra

async def report(mut task: Task) -> int:
    await join_task(task.value)
    if task.events == 4:
        return -1
    return task.joined

def fail(err: Error) -> int:
    eprintln(err.note)
    return 1

@catch(fail)
def main() -> int:
    let s = Scheduler.new(2)
    let first = s.spawn(add, 30)
    let second = s.spawn(report, first)
    s.run()
    let answer = s.result(second)
    println(f"answer {answer}")
    return 0
```

From the repository root, set `COFFEE` to the absolute path of a compiler
that supports `async def`. Build and run the example.

```bash
"$COFFEE" work/answer.cf -I library --verify -j 1 -o work/answer
work/answer
```

```text
input 30
answer 42
```

## Suspend inside a loop

Pass `sum_even` to `s.spawn(sum_even, 5)` with the imports above. It yields
at 0, 2 and 4 and returns 6 on the fourth turn.

```coffee
async def sum_even(mut task: Task) -> int:
    let total = 0
    for i in range(task.value):
        if i % 2 == 0:
            let label = f"adding {i}"
            await yield_now()
            println(label)
            total += i
    return total
```

Each `await` is a statement. Its expression produces a `Wait`. A task resumes
just after the wait, without running the branch condition a second time.
`while`, `break`, `continue` and nested `if/elif/else` work as usual. Integer
ranges (`lo..hi`, `range(hi)`, `range(lo, hi)`) evaluate their bounds once
on entry and exclude the upper bound.

## Function and state rules

- Declare a top-level function with one mutable parameter and an `int`
  result. `Scheduler.spawn` takes a `def(&mut Task) -> int`.
- The frame keeps initialized `let` locals of type `int`, `bool` and owned
  `str`. Annotate computed values, for example `let n: int = task.value`.
  Integer, boolean, string and interpolated string literals need no annotation.
  The frame takes ownership of strings without copying their contents.
  Completion and cancellation release the frame.
- A [resource owner](../../library/std/tests/test_async_owner.cf) such as
  `let g: Guard = Guard(id=4, name="xy")` may cross an `await`. Declare an
  ordinary class before the task. [Classes without a destructor](../../library/std/tests/test_async_plain_frame.cf)
  use the same cleanup path. Fields may hold strings, booleans, integer
  and floating point values, earlier eligible classes, buffers and fixed
  arrays. [Mix buffers and arrays](../../library/std/tests/test_async_container_shapes.cf)
  such as `buf<buf<Ticket>>` and `[buf<Ticket>; 2]`. Use literal extents
  and declare aliases before use.
- Initialize the owner directly, with an earlier non-generic, non-throwing
  factory with an explicit result, or with a [value match](../../library/std/tests/test_async_match_value.cf)
  whose arms construct the same class. The match cannot suspend.
  [Replace a restored owner](../../library/std/tests/test_async_reassign.cf)
  between direct waits or inside a [suspending branch or loop](../../library/std/tests/test_async_owner_resume.cf)
  with a constructor or an unshadowed direct factory returning the same
  class. The right side can read the old value before assignment drops it.
  A skipped arm keeps the original. Buffers and `with` bindings cannot
  be rebound. Inheritance, raw addresses and borrowed fields cannot
  establish ownership across a wait.
  Suspension moves the owner into the frame. Resumption clears its slot.
  Cancellation drops saved owners once in reverse order.
- A [generic owner](../../library/std/tests/test_async_generic_owner.cf)
  such as `Box<Guard>` or `Pair<Box<Box<Guard>>, str>` retains its concrete
  field types. Use a type annotation when a constructor argument is a
  local whose type the frame planner cannot infer. A class can define
  `__drop__(self)`. Its specialized hook runs before its owned fields drop.
- [Shared and mutable references](../../library/std/tests/test_async_places.cf)
  can cross a wait when the compiler can reconstruct them from a saved
  owner. The frame stores the owner once. Resume rebuilds live references
  in dependency order. A copied reference or a reborrow such as `&*view`
  needs no extra frame slot. A mutable scalar can be reborrowed with
  `&mut *view` when the original reference already grants write access.
  The loan covers evaluation of the wait request.

  ```coffee
  let left = &owner.a.b
  let right = &mut owner.n
  await yield_now()
  *right += *left
  ```

  Disjoint fields can remain live together. An overlapping write, moving
  the owner, or rebinding a saved reference is rejected. Keep `&view`
  (a borrow of the local reference slot) within one segment. You can
  write to `owner.n` directly after the last use of its reborrow.
- [Element borrows](../../library/std/tests/test_async_index.cf) such as
  `&owner.items[i]` and `&mut grid[row()][col()]` can cross a wait.
  Each dynamic integer index is evaluated once, in order, when the borrow
  begins. Changing `i` later cannot redirect the reference. Resume uses
  the saved indices only while the borrow is live. For a standalone
  buffer or fixed array, borrow an element. A borrow of the whole local
  container, a slice or an element of a temporary cannot cross the wait.
- A [reference returned by a direct call](../../library/std/tests/test_async_projection.cf)
  can cross a wait when the first argument or receiver names a saved
  local owner. The compiler must see a single final return of the first
  parameter, `self` or a borrow of a fixed field on either. For example,
  if `lookup` returns `&self.item`, a borrow written as `&p.lookup().n`
  resumes as `&p.item.n`. A function returning `&mut p.item.n` can likewise
  supply `let n = borrow_item(&mut p)`. The call runs once at the binding.
  Keep the borrow within one segment if the body is unavailable, a
  branch selects the result, or the borrow indexes a call result directly
  (`&p.lookup()[i]`).
- A [standalone buffer](../../library/std/tests/test_async_buffer_lifetime.cf) may
  cross `await` when created by `new_buf(T, n)` or an earlier direct,
  non-throwing factory returning `buf<T>`. The same rule applies to
  [factory results](../../library/std/tests/test_async_factory_frames.cf)
  such as `[[Ticket; 2]; 2]` and `buf<[Ticket; 2]>`. Fixed dimensions must
  be literal, and any explicit annotation must match. A fresh literal such as
  `let xs: [int] = [4, 7]` gets fixed `[int; 2]` backing storage. An explicit
  `let xs: [int; 2] = [4, 7]` preserves the type and length checks. The
  length must be an integer literal. Each live
  declaration has a private owner. Slot zero lives in the frame. Extra
  slots unwind before it. A named alias can stand for a checked owning type. Borrowed slices and rebinding are rejected.
- Use [`with acquire() as g:`](../../library/std/tests/test_async_with.cf)
  to hold an eligible owner for the entire block, even after its last use.
  The same constructor and factory rules apply. Each entry acquires once.
  Resuming preserves field updates. Leaving the block normally or through
  `return`, `break` or `continue` releases the owner once. Cancellation
  unwinds nested blocks from the inside out. You may borrow the owner
  across a wait with the same rules for references. You cannot move, rebind or delete it.
- A statement containing a possible suspension starts a new segment, even
  when the branch is skipped. Keep other borrows and unsupported owners within
  one segment. A local destructor can run at the end of that segment.
  The compiler rejects unsupported locals used across the boundary.
- A [`match` arm](../../library/std/tests/test_async_match.cf) may suspend.
  The task resumes in the selected arm without evaluating the subject or
  guards again. Use literals, wildcards or patterns that bind no names in
  any arm of a suspending match. A match without waits can still bind names.
- The [body of a try statement](../../coffee/parser/tests/test_async_try.cf)
  may suspend. An error after resumption still reaches its handler. Cancellation
  releases saved owners without entering the handler. See the
  [resource tests](../../library/std/tests/test_async_group_resources.cf).
- The first wait in an `except` handler must be a direct statement. Save
  any needed error data in eligible locals first. The error binding ends
  at suspension. A later error reaches the outer handler. See the
  [worked example](../../coffee/parser/README.md#suspending-inside-try-and-except).
- Keep waits out of expressions, collection loops and nested functions.

For a custom step driver, the [compiler](../../coffee/parser/src/coroutine.cf)
reads `pc: int` (initially 0), calls `suspend_at(request, state)` and returns 0
on suspension. Keep the supplied state until the next call. Provide
`save_int`/`load_int`, `save_bool`/`load_bool` and `save_str`/`load_str` for
the types used. Classes also require `save_owner` and `load_owner` with
per-slot cleanup as in [Task](../../library/std/src/tasks.cf). Integer ranges
and captured indices use integer slots. Each dynamic subscript needs one
slot. Integer literals need none. The standard implementation moves a
64-bit string handle and clears the source slot.
Application code should leave the cursor and storage to the scheduler.

## Parent-owned task groups

Use `await task.start_child(step, value)` to start a child on this scheduler.
The parent resumes with the new task ID in `task.joined`. Save it before the
next wait. `await join_children()` waits for the current group and
`await cancel_children()` cancels it. An individual `join_task(id)` can still
read a finished result. [See the running example](../../library/std/tests/task_groups.md).

Returning or cancelling the parent cancels unfinished descendants. The
scheduler releases suspended frames after their children, newest sibling
first. Locals in a returning step may already have been destroyed.
Use `return task.fail(code, note)` to report an error. That cancels the
owning tree and passes the error to `tick` or `run`. Other roots can resume
on the next call. A scheduler-wide deadlock or poll failure aborts all
roots with pending groups. Completed slots remain allocated until `reset()`.
This is cooperative scheduling on one thread.

## Closing a scheduler

`scheduler.cancel_all()?` cancels unfinished tasks in reverse spawn order.
It unregisters their waits before releasing the frames. IDs and results
survive until `reset()`. `scheduler.close()?` also prevents new work and
is safe to repeat. Use `with Scheduler.new(2)? as scheduler:` inside a
function that propagates `Error` for automatic cleanup on scope exit.
Call `close` explicitly when cleanup errors must reach the caller.

Close and cancellation of the running task require a segment boundary.
See the [closure tests](../../library/std/tests/test_scheduler_close.cf)
and a [two-task JIT host](../../coffee/jit/tests/isolated/task_module.cf).
The scheduler remains cooperative and single-threaded.

## Waits and results

Read `task.events` after resumption. Socket events form a bit mask, so
check individual bits. Readiness and timeout can arrive together.

| Wait | On resumption |
| --- | --- |
| `yield_now()` or `delay(0)` | Ready on the next turn, events 0 |
| `delay(ms)` with positive `ms` | Timer expired, events 8 |
| `readable(fd, ms)` or `writable(fd, ms)` | Read 1, write 2, error or hangup 4, timeout 8 |
| `join_task(id)` | Success sets `task.joined` to the result and events to 0. Cancellation sets events to 4. |

Timeouts run from suspension and accept 0 through 2,147,483,647 milliseconds.
Keep the socket open until resumption or cancellation. Perform the I/O
after checking readiness.

`Scheduler.new(capacity)` reserves a positive number of slots. Each
`spawn(step, value)` sets `task.value` and returns an ID. `tick(max_ms)`
runs at most one step per ready task and returns the number of steps run.
`max_ms` limits the poll wait. Use `tick(0)` to poll immediately or `run()`
to continue until all tasks finish.

`cancel(id)` releases the task's state and wakes joiners on the next turn.
`result(id)` raises error 1 for an unknown ID, 2 for cancellation and 3
for unfinished work. If all live tasks are blocked on joins, `tick` raises
error 4. It also detects a [stalled subtree](../../library/std/tests/task_subtrees.md)
inside one task tree even when another root has a timer or can run. The
scheduler cancels the affected tree before raising error 4. Cycles spanning
roots still depend on the scheduler-wide check.
Finished tasks retain their slots until `reset()`, which
requires zero active tasks and invalidates all IDs.

Run the [scheduler test](../../library/std/tests/test_tasks.cf) from the
repository root. It uses local TCP sockets for the readiness checks.

```bash
(cd library/std && tea test --compiler "$COFFEE" -j 1 tests/test_tasks.cf)
```
