<a id="教程写编译并运行第一个-coffee-程序"></a>

# Write and run your first Coffee program

[简体中文](first-program.zh-CN.md)

In about ten minutes, you'll write a program that prints the first ten
Fibonacci numbers, compile it and run it. The last two steps show how to
inspect the machine code and link the program yourself.

On x86-64 or AArch64 Linux, [build the compiler](../how-to/build-the-compiler.md)
if you don't already have `target/coffee-seed/coffee2`. Only the optional
steps use `objdump` and a system C compiler (`cc`).

<a id="1-写程序"></a>

## 1. Write the program

Start in the repository root. Run these commands in Bash and stay in the
example directory for the rest of the tutorial.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
mkdir -p "$W/first-program"
cd "$W/first-program"
```

Save the following code as `hello.cf`. Keep the indentation, which tells
Coffee where each block begins and ends.

```coffee
from libc import write of c

def fib(n: int) -> int:
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

def main() -> int:
    for i in 0..10:
        let value = fib(i)
        let line = f"fib({i}) = {value}\n"
        write(1, line, len(line))
    return 0
```

- `def fib(n: int) -> int` defines a function that takes an integer and
  returns an integer. For 0 and 1, `fib` returns its argument. For larger
  inputs, it adds the two preceding Fibonacci numbers.
- Execution starts in `main`. The range `0..10` includes 0 and stops before
  10. On each iteration, the formatted string (`f"..."`) inserts `i` and
  `value` into a line ending in a newline (`\n`).
- The first line imports the C declaration of `write`. Coffee's bundled
  runtime provides the implementation for this build. `write` sends
  `len(line)` bytes to standard output (file descriptor 1).

<a id="2-编译"></a>

## 2. Compile

```bash
coffee2 hello.cf -j 1 -o hello
```

The compiler generates native machine code. `-o hello` names the resulting
executable. This command normally succeeds without printing anything.

<a id="3-运行"></a>

## 3. Run

```bash
./hello
```

You should see these ten lines.

```text
fib(0) = 0
fib(1) = 1
fib(2) = 1
fib(3) = 2
fib(4) = 3
fib(5) = 5
fib(6) = 8
fib(7) = 13
fib(8) = 21
fib(9) = 34
```

After the loop, `return 0` in `main` tells the shell the program succeeded.

<a id="4-看一眼编译器生成了什么"></a>

## 4. Inspect the machine code (optional)

With `--emit-obj`, the compiler stops before linking and leaves a native
object file, `hello.o`. Use `objdump` to see the first 30 lines of its
disassembly.

```bash
coffee2 hello.cf -j 1 --emit-obj -o hello.o
objdump -d hello.o | sed -n '1,30p'
```

Omit the pipe and `sed` to see all the instructions. To see Coffee's
intermediate representation, add `--emit-ir` to the `coffee2` command
above. The old Rust compiler's `--emit-llvm` option is no longer available.

<a id="5-自己链接"></a>

## 5. Link the object yourself (optional)

Use the system C compiler to link `hello.o` from step 4 into a second
executable. You can skip the `objdump` command if you only want to link it.

```bash
cc hello.o -o hello_again -lm
./hello_again
```

You should see the same ten lines as in step 3.

<a id="你完成了什么"></a>

## Next steps

You've compiled and run your first Coffee program. To explore further,
try one of these guides.

- [Call a function from your own C library](../how-to/link-a-c-library.md).
- [Explore the compiler options](../reference/cli.md).
- [Read the Coffee syntax reference](../../SYNTAX.md).
