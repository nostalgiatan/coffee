<a id="如何生成目标文件和检查机器码"></a>

# Generate object files and inspect machine code

[简体中文](emit-machine-code.zh-CN.md)

Follow the [build guide](build-the-compiler.md) to add `target/coffee-seed`
to your `PATH`. Run the commands below on Linux in the directory containing
`prog.cf`. You can use the [first program](../tutorials/first-program.md)
saved as `prog.cf`. By default, `coffee2` reads its own ELF header to
select the target architecture.

<a id="直接生成可执行文件"></a>

## Build and run an executable

```bash
coffee2 prog.cf -j 1 -o prog
./prog
```

When Coffee's bundled runtime and any static libraries cover the program's
imports, the driver tries the built-in linker, `cfld`. You can request
static linking with `--static`. If the program also qualifies for automatic
static linking, the driver can still fall back to dynamic linking on failure.
See [Call a function from a C library](link-a-c-library.md) for details.

<a id="只生成目标文件"></a>

## Stop after generating an object file

```bash
coffee2 prog.cf -j 1 --emit-obj -o prog.o
```

`--emit-obj` skips linking. If you omit `-o prog.o`, the compiler appends
`.o` to the full source filename, giving you `prog.cf.o`.

On Linux, you can link the native object yourself with the system C
compiler. This command links the math library and writes the executable
to `prog`.

```bash
cc prog.o -o prog -lm
```

<a id="交叉生成"></a>

## Cross-compile for another target

These commands produce an AArch64 Linux object file, a static RISC-V
Linux executable and a Windows x86-64 COFF object file, in that order.

```bash
coffee2 prog.cf -j 1 --target=aarch64-linux --emit-obj -o prog.a64.o
coffee2 prog.cf -j 1 --target=riscv64-linux --static -o prog.rv64
coffee2 prog.cf -j 1 --target=x86_64-windows --emit-obj -o prog.obj
```

Run `prog.rv64` on a 64-bit RISC-V Linux system or under an emulator.
To build a Windows executable directly, replace `--emit-obj -o prog.obj`
in the last command with `-o prog.exe`. Coffee uses its built-in PE linker
for supported imports. Add `--dynamic` to use MinGW-w64 on Linux.

<a id="检查生成的指令"></a>

## Inspect the instructions

```bash
objdump -dr prog.o
```

`-d` disassembles the code. `-r` shows relocations alongside the
instructions so you can see which symbols the linker needs to resolve.

<a id="调试"></a>

## Troubleshoot code generation

- If you see `machine code: N functions could not be translated`, look
  for the earlier `no machine code for function` message to identify the
  function. Recompile with `--emit-ir --verify --emit-obj` to print and
  check the intermediate representation (IR) that reaches the backend.
- To see whether optimization affects the problem, compile the same
  source with `-O0` to disable IR optimization. Compare the result with
  the default build.

<a id="相关"></a>

## Related reading

- Check target conventions and limits for [x86-64](../reference/x86-backend.md),
  [AArch64](../reference/aarch64-backend.md), [RISC-V](../reference/riscv64-backend.md)
  and [Windows](../reference/windows-backend.md).
- Read about the [backend design trade-offs](../explanation/backend-choices.md).
