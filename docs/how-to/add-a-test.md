<a id="如何添加测试"></a>

# Add a regression test

[简体中文](add-a-test.zh-CN.md)

Find the compiler stage that first produces the wrong result. Write a minimal
test there, run it to reproduce the bug and run it again after the fix.

<a id="放在哪里"></a>

## Choose a test file

Create `tests/test_<topic>.cf` in the package for that stage, or add a
case to `main` in an existing test file. Each file is a standalone program.
By convention, `main` returns the number of failed checks.

Tea runs `test_<topic>.cf` in the package's `target/test/test_<topic>/`
directory. Give each file in a single run a unique name, even if the files
live in different directories.

For bugs involving imports across files, command-line options or linker
selection, write a test in `coffee/driver/tests/` that calls `coffee2`
directly.

<a id="写一条运行类测试coffeeir"></a>

## Check a program's exit code in `coffee/ir`

Save this example as `coffee/ir/tests/test_exit.cf`. The `expect_exit`
helper in [drive.cf](../../coffee/ir/src/drive.cf) compiles, links and
runs the program in the string. It returns `0` if the program exits with
the expected code and `1` if the check fails.

```coffee
from drive import *

def main() -> int:
    let m = 0
    m = m + expect_exit("def main() -> int:\n    return 3\n", 3)
    return m
```

Here the program in the string returns `3`, so the test itself returns
`0`. Only the low eight bits of the program's return value reach the
caller. If the program returns `318`, pass `62` as the expected exit code.

Both `expect_exit` and `expect_mc` call `build_src(src, 1)` to generate
machine code and `run_object` to link and run it. Use `expect_mc` if you
want a separate diagnostic when the compiler produces no object file.

These helpers require Clang and AddressSanitizer. Use `expect_exit_early`
or `expect_mc_early` only when the program should exit early, as it does
when a bounds check fails. These variants disable leak detection and
leave the other sanitizer checks enabled.

<a id="写一条优化器测试"></a>

## Test an optimization

In [test_opt.cf](../../coffee/ir/tests/test_opt.cf), insert this block
just before the final `return m` in `main`. Indent it to match the
surrounding code. It uses the existing failure count `m` and the helpers
defined in that file.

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

The function allocates 16 bytes and immediately frees them. After
optimization, `sound` checks that the intermediate representation (IR)
is valid. `count_op` counts the remaining `Alloc` instructions and
`expect` checks that the count is zero. The numbers `101` and `102`
identify the checks in failure messages.

<a id="确认测试真的有用"></a>

## Confirm the test catches the bug

Run the test before applying the fix. Check that it fails for the reason
you expected. Apply the fix and repeat the same command. Look for your
file marked `ok` and a nonzero pass count in the summary.

<a id="相关"></a>

## Related reading

- [Run the tests](run-the-tests.md)
