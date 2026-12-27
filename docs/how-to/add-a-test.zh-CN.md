# 如何添加测试

[English](add-a-test.md)

找到最先出错的编译阶段，在那里写一个能复现问题的最小测试。先确认测试失败，修复后再跑一次。

## 放在哪里

在相应包的 `tests/` 下新建 `test_<主题>.cf`，或者在现有文件的 `main` 里追加。每个文件是独立程序，约定 `main` 返回失败数。子进程的工作目录是包内的 `target/test/test_<主题>/`，同一次运行的文件名应互不重复。

## 写一条运行类测试(coffee/ir)

[drive.cf](../../coffee/ir/src/drive.cf) 的 `expect_exit(源码, 期望退出码)` 把源码编译、链接、运行，比较退出码，返回 0 或 1。

```coffee
from drive import *

def main() -> int:
    let m = 0
    m = m + expect_exit("def main() -> int:\n    return 3\n", 3)
    return m
```

`expect_exit` 和 `expect_mc` 都调用 `build_src(src, 1)` 生成机器码，再用 `run_object` 链接运行。后者单独报告没有生成目标文件的情况。仅在预期程序中途退出（如越界检查失败）时，用 `expect_exit_early` 或 `expect_mc_early` 关闭泄漏检测。涉及跨文件导入、命令行或链接选择的回归，放到 `coffee/driver/tests/` 直接调用 `coffee2`。

退出码只有低 8 位。期望值写 `318` 时实际得到 `62`。

## 写一条优化器测试

在 [test_opt.cf](../../coffee/ir/tests/test_opt.cf) 的 `main` 内复用已有的失败计数 `m` 和文件内的 `count_op`、`expect`、`sound`。下面检查仅分配后立即释放的对象已被消除，并验证优化后的 IR。

```coffee
let f = new_fun("name", int(Rp.I64))
let b = f.new_block()
f.set_block(b)
let heap_ptr = f.alloc(16)
f.free_n(heap_ptr, 16)
f.ret_v(f.cint(int(Rp.I64), 0))
optimize(&mut f)
m = m + sound(101, &f)
m = m + expect(102, count_op(&f, int(Op.Alloc)), 0)
```

## 确认测试真的有用

先在修复前复现失败，核对报错与预期一致，再用同一条命令检查修复。确认汇总中有目标文件且通过数大于零。

## 相关

- 运行方式:[如何运行测试](run-the-tests.zh-CN.md)
