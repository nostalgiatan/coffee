# Parent-owned task groups

[The test](test_task_groups.cf) exercises [std.tasks](../src/tasks.cf) on one
cooperative scheduler. From the repository root, set `COFFEE` to an absolute
compiler path with async owner support and run the following commands.

```bash
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
"$COFFEE" library/std/tests/test_task_groups.cf -I library --verify -j 1 -o work/test_task_groups
work/test_task_groups
```

A zero exit status means the tests passed for barriers, result lookup,
cancellation, error propagation, isolation, callback reentry and a 256-level tree.
The test uses no sockets. It cancels long timers before they expire and
checks both reactor slots and destructor order.

## Starting and waiting

```coffee
from std.tasks import Task, join_children, join_task, yield_now

async def increment(mut task: Task) -> int:
    await yield_now()
    return task.value + 1

async def parent(mut task: Task) -> int:
    await task.start_child(increment, 20)
    let first: int = task.joined
    await task.start_child(increment, 30)
    await join_children()
    if task.events == 4:
        return -1
    await join_task(first)
    return task.joined
```

Call `s.spawn(parent, 0)?` on a scheduler with at least three slots.
Each root owns its own tree. Every task has one current group of direct
children. A child can start its own group. The scheduler links fresh IDs
after the starting step returns. Frames hold a typed callback and integer
input. They never borrow the scheduler or the parent's stack.

| Operation | Effect |
| --- | --- |
| `await task.start_child(step, value)` | Resume with the child ID in `task.joined`. Issue exactly one start per suspension. |
| `await join_children()` | Wait for every direct child, then consume the group. `joined` counts all direct children since the last barrier. `events` is 4 if any was cancelled, otherwise 0. An empty barrier yields once. |
| `await cancel_children()` | Cancel outstanding descendants, then report and consume the same group as a join. |
| `s.cancel_children(id)?` | Cancel descendants between steps. Leave the parent alive and the group available for its next barrier. |
| `s.cancel(id)?` | Cancel the whole subtree including its root. |

A child finishes only after its own scope closes. Returning early cancels
unfinished descendants before publishing the parent's integer result.
Use a barrier before returning when children should finish normally.
Individual joins observe results independently of barriers. Finished slots
retain results and consume capacity until `reset()`. IDs are scheduler-local
and become invalid on reset.

## Cleanup and limits

- Subtree cancellation visits the newest sibling first and releases each
  suspended frame after its descendants. It unregisters the wait before
  dropping the frame. Repeating cancellation runs no more destructors.
  Ordinary local destructors in a returning step can already have run by
  the time the scheduler regains control. Keep socket owners valid through
  the last wait and never pass borrowed addresses as integer inputs.
- Use `return task.fail(code, note)` for explicit failure. All ordinary
  integers, including negatives, remain valid results. A failure, invalid
  suspension or child capacity error cancels the owning tree and propagates
  the original error from `tick` or `run`. Unfinished members then report
  cancellation. The host can resume other roots with another call to `run`.
- A child cannot join an ancestor. More general join cycles are detected
  when the scheduler has no runnable task or pending reactor wait. A poll
  failure or scheduler-wide deadlock aborts all roots with outstanding
  groups. Independent flat tasks remain under host control.
- There is no preemption, cross-thread cancellation, automatic exception
  capture from a step, or recovery from panic. A blocking step stalls all
  tasks. Use the wait helpers and `Task.new` instead of constructing internal
  frames or changing scheduler links.
