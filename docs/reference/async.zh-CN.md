# 异步函数与 `std.tasks`

[English](async.md)

`async def` 每次运行到 `await` 或返回整数为止。
[调度器](../../library/std/src/tasks.cf)让就绪任务轮流执行。
每一步都要尽快结束，因为一次阻塞调用就会拖住同一调度器上的所有其他任务。

macOS 的[等待接口](../../library/std/src/platform/macos/net_host.cf)通过 libSystem 的 `poll` 支持任务调度。[定时器测试](../../library/std/tests/test_reactor_timer.cf)无需打开套接字。[TCP 等待](../../library/std/tests/test_tcp_loopback.cf)在 macOS、Linux 和 Windows 上使用同一套 `std.net` 接口。

## 挂起时保留库资源

静态客户端可以让导入的资源类跨过 `await`。在任务定义之前，显式导入类和返回该类的库函数，两者都可使用 `as` 别名。编译器根据已校验的 CFL2 目录确认类布局和所有权。普通类无需自定义析构钩子。类或其子对象声明了释放绑定时，仍须提供对应实现。仅有 C 声明、借用参数或未导入的类都不足以证明所有权。

[示例](../../coffee/ir/tests/portable/client/frame_client.cf)同时运行两个持有 [Bundle](../../coffee/ir/tests/portable/frame_fields.cf) 的任务。正常完成时把资源移交给库，取消、调度失败和任务销毁时只清理帧里仍持有的资源。

## 父任务管理子任务组

用 `await task.start_child(step, value)` 启动子任务，恢复后从 `task.joined` 取出子任务 ID，在下次等待前保存。`await join_children()` 等待当前组，`await cancel_children()` 取消当前组。单个任务的结果仍可用 `join_task(id)` 读取。见[可运行示例](../../library/std/tests/task_groups.md)。

父任务提前返回或取消时，调度器取消未完成的后代。挂起帧先释放子任务，再释放父任务，同级按创建逆序处理。正在返回的步骤可能已经析构了局部变量。`return task.fail(code, note)` 取消所属任务树，由 `tick` 或 `run` 传出错误，其他根任务可在下次调用时继续。全局死锁或轮询失败会取消所有带未处理子任务组的根任务。完成的任务占用槽位直到 `reset()`。调度仍在单线程上协作进行。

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

## 在循环中挂起

沿用上面的导入，调用 `s.spawn(sum_even, 5)`。任务在 0、2、4 各让出一次执行机会，第四轮返回 6。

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

每个 `await` 都是独立语句，后面的表达式产生一个 `Wait`。任务从该语句之后继续执行，恢复时不会重复判断已经选定的分支。可以使用嵌套的 `if/elif/else`、`while`、`break` 和 `continue`。整数范围 `lo..hi`、`range(hi)`、`range(lo, hi)` 在进入循环时只求值一次，不含上界。

## 关闭调度器

`scheduler.cancel_all()?` 按创建顺序的逆序取消未完成任务，先撤销等待登记，再释放任务帧。ID 和结果保留至 `reset()`。`scheduler.close()?` 还会拒绝新任务，可以重复调用。`with` 在离开作用域时自动清理。需要处理清理错误时显式调用 `close`。关闭调度器或取消当前任务应在执行段之间进行。参见[关闭测试](../../library/std/tests/test_scheduler_close.cf)和[双任务 JIT 宿主](../../coffee/jit/tests/isolated/task_module.cf)。

## 函数与状态

- 在顶层定义函数，使用一个可变参数并返回 `int`。`Scheduler.spawn` 接受的函数类型为 `def(&mut Task) -> int`。
- 任务帧可以保存已初始化的 `let` 局部变量，支持 `int`、`bool` 和拥有所有权的 `str`。计算结果要标明类型，例如 `let n: int = task.value`。整数、布尔、字符串和插值字符串字面量可以省略类型。字符串通过所有权转移进出任务帧，无需复制内容。任务完成或取消时释放任务帧。
- [独立缓冲区](../../library/std/tests/test_async_buffer_lifetime.cf)可以跨 `await`。使用 `new_buf(T, n)` 或此前声明、直接返回 `buf<T>` 的无异常工厂。也支持直接返回多维定长数组或 `buf<[Ticket; 2]>` 的[工厂函数](../../library/std/tests/test_async_factory_frames.cf)，各维长度须为字面量，显式标注须与返回类型一致。`let xs: [int] = [4, 7]` 这样的新字面量由 `[int; 2]` 存储。也可显式写 `let xs: [int; 2] = [4, 7]`，长度必须是整数字面量，仍检查长度与元素类型。每个跨挂起声明有一个私有所有者。首槽内嵌在任务帧中，取消时先逆序释放额外槽位，再释放首槽。支持已证明的拥有型别名，拒绝借用切片和重绑定。
- [资源所有者](../../library/std/tests/test_async_owner.cf)可用 `let g: Guard = Guard(id=4, name="xy")` 跨 `await` 存活。先声明字段类型和类，再声明任务。[没有析构钩子的类](../../library/std/tests/test_async_plain_frame.cf)也会按类型清理字段。字段可含字符串、布尔值、整数、浮点数、已声明的合格类、缓冲区和定长数组。支持[混合嵌套](../../library/std/tests/test_async_container_shapes.cf)，例如 `buf<buf<Ticket>>` 和 `[buf<Ticket>; 2]`。数组长度使用整数字面量，别名须提前声明。
- 可直接构造、调用显式标注返回类型且不抛错的非泛型工厂，或用[每个分支构造同一类的值匹配](../../library/std/tests/test_async_match_value.cf)初始化所有者。值匹配内部不能挂起。两次直接等待之间或[含挂起点的分支和循环](../../library/std/tests/test_async_owner_resume.cf)中，可以用同类构造器或未被遮蔽的直接工厂替换所有者。右侧可先读取旧值，赋值时析构旧值。跳过赋值的路径保留原值。缓冲区和 `with` 绑定不能重绑定。暂不支持继承、裸地址和借用字段跨挂起点。挂起时所有者移入任务帧，恢复时清空槽位，取消时按逆序各析构一次。
- [泛型所有者](../../library/std/tests/test_async_generic_owner.cf)支持 `Box<Guard>`、`Pair<Box<Box<Guard>>, str>` 等具体实例。构造器从局部变量取值且无法提前推断类型时请写出完整类型。泛型类可定义 `__drop__(self)`，按具体类型特化，先调用钩子，再释放字段。
- 编译器能从已保存的所有者重建的[只读与可变引用](../../library/std/tests/test_async_places.cf)可以跨等待。任务帧只保存一次所有者，恢复后按依赖顺序重建仍在使用的引用。引用别名、`&*view` 和对可变标量的 `&mut *view` 都不增加帧槽位。借用覆盖等待表达式的求值过程。

  ```coffee
  let left = &owner.a.b
  let right = &mut owner.n
  await yield_now()
  *right += *left
  ```

  不重叠的字段可同时使用。不能重叠写入、移动所有者或重新绑定保存的引用。指向局部引用槽的 `&view` 须留在同一执行段。最后一次使用对 `owner.n` 的再借用后，可以再次直接写入该字段。
- [元素借用](../../library/std/tests/test_async_index.cf)如 `&owner.items[i]` 和 `&mut grid[row()][col()]` 可以跨等待。建立借用时，各动态整数下标按顺序求值一次。之后修改 `i` 不会改变引用指向的元素。恢复时用已保存的下标重建仍在使用的引用。对于独立缓冲区或定长数组，请借用元素。对整个局部容器、切片或临时值中元素的借用不能跨等待。
- [直接调用返回的引用](../../library/std/tests/test_async_projection.cf)要跨等待，首个实参或接收者须指向已保存的局部所有者。编译器须能从函数末尾唯一的返回语句确定引用指向首个形参、`self` 或其固定字段。例如，若 `lookup` 返回 `&self.item`，则 `&p.lookup().n` 会按 `&p.item.n` 重建。返回 `&mut p.item.n` 的函数也可用于 `let n = borrow_item(&mut p)`。调用只在绑定时执行一次。若函数体不可见、返回路径由分支决定，或直接对调用结果取下标（如 `&p.lookup()[i]`），借用须留在同一执行段。
- [`with acquire() as g:`](../../library/std/tests/test_async_with.cf) 可让上述资源跨挂起点存活到块退出，即使之后不再读取它。每次进入块只获取一次。正常离开、提前返回、跳出循环或取消时各释放一次，嵌套资源从内向外释放。块内可按上述规则跨等待借用资源，不能移走、重新绑定或提前删除。
- [`try` 主体](../../coffee/parser/tests/test_async_try.cf)可挂起。恢复后抛出的错误仍交给原处理器。取消会[释放已保存的资源](../../library/std/tests/test_async_group_resources.cf)，不会执行错误处理器。
- `except` 处理器的首次 `await` 必须是直接语句。挂起前把所需错误字段保存到可跨挂起点的局部变量，恢复后不能再使用原错误绑定。处理器内的新错误交给外层处理。
- 表达式、集合循环和嵌套函数内暂不支持挂起。

自定义任务驱动需要提供初值为 0 的 `pc: int`。[编译器](../../coffee/parser/src/coroutine.cf)在挂起时调用 `suspend_at(request, state)` 并返回 0。任务需保留该状态至下一次调用，并按用到的类型提供 `save_int`/`load_int`、`save_bool`/`load_bool` 和 `save_str`/`load_str`。类还需要 `save_owner` 和 `load_owner`，按槽位清理，参见 [Task](../../library/std/src/tasks.cf)。整数范围和捕获的下标也使用整数槽位。每个动态下标占一个槽位，整数字面量下标无需槽位。标准库按 64 位句柄移动字符串并清空原槽位。应用代码应将状态和槽位交给调度器管理。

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
如果所有剩余任务都阻塞在 `join_task`，`tick` 抛出错误码 4。即使其他根任务仍可运行或持有定时器，调度器也能发现[同一任务树内无法继续的循环等待](../../library/std/tests/task_subtrees.md)，先取消受影响的任务树，再抛出错误码 4。跨根的环仍依赖全局检查。
任务结束后仍占用槽位。所有任务结束后才可调用 `reset()`，此时所有旧 ID 失效。

在仓库根目录运行[调度器测试](../../library/std/tests/test_tasks.cf)。
测试使用本地 TCP 套接字检查就绪事件。

```bash
(cd library/std && tea test --compiler "$COFFEE" -j 1 tests/test_tasks.cf)
```
