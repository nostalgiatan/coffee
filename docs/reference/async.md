# Async functions and `std.tasks`

[简体中文](async.zh-CN.md)

An `async def` runs until it reaches an `await` or returns an integer.
The [scheduler](../../library/std/src/tasks.cf) runs ready tasks in turn.
Keep each step short. A blocking call delays every other task on that scheduler.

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

## Function and state rules

- Declare a top-level function with one mutable parameter and an `int`
  result, as in `async def add(mut task: Task) -> int`. A custom task type
  can provide `resume_at` and `suspend`, plus `save_int` and `load_int` for
  saved integers. `Scheduler.spawn` takes a `def(&mut Task) -> int`.
- Write each `await` on its own line directly in the function body.
  Keep it outside branches, loops and expressions. With `Task`, the
  expression after `await` produces a `Wait`.
- Only outermost locals declared as `let n: int = ...` or initialized
  with an integer literal such as `let extra = 12` survive suspension.
  Use the explicit type for computed integers, including `task.value`.
  Keep owned strings in `task.text`. Keep local resources and borrows
  within one step.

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
for unfinished work. A cycle that leaves only blocked joins raises error 4
from `tick`. Finished tasks retain their slots until `reset()`, which
requires zero active tasks and invalidates all IDs.

Run the [scheduler test](../../library/std/tests/test_tasks.cf) from the
repository root. It uses local TCP sockets for the readiness checks.

```bash
(cd library/std && tea test --compiler "$COFFEE" -j 1 tests/test_tasks.cf)
```
