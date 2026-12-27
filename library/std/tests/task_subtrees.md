# Task subtree cleanup

[The regression test](test_task_subtrees.cf) uses the public waits and
scheduler operations in [std.tasks](../src/tasks.cf). From the snapshot root,
run it with a compiler that supports async owners.

```sh
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
coffee2 library/std/tests/test_task_subtrees.cf -I library --verify -j 1 -o work/test_task_subtrees
work/test_task_subtrees
```

On Linux, `(ulimit -s 128 && work/test_task_subtrees)` also checks cleanup
with a 128 KiB stack. The test opens no sockets. It limits how many times it calls `tick(0)` while
waiting for all long timers to cancel.

## What to check

- Task 2 waits for branch 4, which waits for child 6, which waits for 2.
  On the baseline, a timer in a different branch lets the next tick return
  zero without releasing the tree. Once the root waits for the group or
  joins task 2, the next tick must report error 4 before polling. The
  independent root keeps its timer and can finish on a later tick.
- A root that can still resume may cancel its own children. Two siblings
  can also join the same timer. Neither case should raise a cycle error.
- A chain of 1,024 owners exercises a cycle, an explicit error with a
  generated note and a failed child start at capacity. Each case checks
  release order, timer removal, saved owner slots, retained results,
  repeated cancellation and reuse after reset.

## Detection limits

A local cycle needs a join to an older ID in the same tree. When a new wait
could close such a cycle, the scheduler iteratively marks tasks that might
resume or be cancelled by a parent. The check uses linear time and temporary
space in the number of allocated IDs. Unchanged idle polls skip it.

Timers, socket waits and joins to other trees count as possible progress.
Cycles spanning roots still rely on scheduler-wide deadlock detection.
When all tasks are blocked on joins, the existing scheduler-wide rule
cancels roots with outstanding groups and leaves flat tasks to the host.
