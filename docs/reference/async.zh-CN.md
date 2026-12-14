# 异步函数与 `std.tasks`

[English](async.md)

`async def` 每次运行到 `await` 或返回整数为止。
[调度器](../../library/std/src/tasks.cf)依次运行就绪任务。
每一步都应尽快结束。阻塞调用会让同一调度器上的其他任务一起等待。

## 运行两个任务

在仓库根目录创建 `work/`，将下面的程序保存为 `work/answer.cf`。
第一个任务保存输入，主动让出执行权，恢复后加 12。
第二个任务等待第一个任务的结果。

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

在仓库根目录将 `COFFEE` 设为支持 `async def` 的编译器绝对路径。
编译并运行示例。

```bash
"$COFFEE" work/answer.cf -I library --verify -j 1 -o work/answer
work/answer
```

```text
input 30
answer 42
```

## 函数与状态

- 在顶层定义函数，使用一个可变参数并返回 `int`，例如
  `async def add(mut task: Task) -> int`。自定义任务类型可以实现
  `resume_at` 和 `suspend`，如需保存整数，再实现 `save_int` 和 `load_int`。
  `Scheduler.spawn` 接受的函数类型为 `def(&mut Task) -> int`。
- 每个 `await` 必须在函数体最外层单独占一行，不能放入分支、循环或
  表达式中。使用 `Task` 时，`await` 后的表达式产生一个 `Wait`。
- 跨暂停点只保存函数体最外层两种形式的局部变量，即显式声明类型的
  `let n: int = ...` 和用整数字面量初始化的 `let extra = 12`。
  包括 `task.value` 在内的计算结果都要显式标注 `int`。
  需要跨暂停点持有的字符串放在 `task.text` 中。局部资源和借用只在同一步内使用。

## 等待与结果

恢复后读取 `task.events`。套接字事件是位掩码，请逐位检查。
就绪和超时可以同时发生。

| 等待 | 恢复时的状态 |
| --- | --- |
| `yield_now()` 或 `delay(0)` | 下一轮就绪，事件值为 0 |
| `delay(ms)`，其中 `ms` 为正数 | 计时结束，事件值为 8 |
| `readable(fd, ms)` 或 `writable(fd, ms)` | 可读 1，可写 2，错误或挂断 4，超时 8 |
| `join_task(id)` | 目标成功时，`task.joined` 保存结果，事件值为 0。目标取消时，事件值为 4。 |

超时从暂停时算起，范围为 0 到 2,147,483,647 毫秒。
在任务恢复或取消前保持套接字打开。确认就绪后再执行读写。

`Scheduler.new(capacity)` 预留指定数量的槽位，容量必须为正数。
`spawn(step, value)` 设置 `task.value` 并返回任务 ID。
每次 `tick(max_ms)` 对每个就绪任务最多执行一步，返回本轮执行的总步数。
`max_ms` 限制轮询等待的毫秒数。用 `tick(0)` 立即轮询，或用 `run()` 持续调度到所有任务结束。

`cancel(id)` 释放任务状态，调度器在下一轮唤醒等待其结果的任务。
`result(id)` 对未知 ID 抛出错误码 1，对已取消的任务抛出 2，对未完成的任务抛出 3。
如果循环等待导致所有剩余任务都阻塞在 `join_task`，`tick` 抛出错误码 4。
任务结束后仍占用槽位。所有任务结束后才可调用 `reset()`，此时所有旧 ID 失效。

在仓库根目录运行[调度器测试](../../library/std/tests/test_tasks.cf)。
测试使用本地 TCP 套接字检查就绪事件。

```bash
(cd library/std && tea test --compiler "$COFFEE" -j 1 tests/test_tasks.cf)
```
