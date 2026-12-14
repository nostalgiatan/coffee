# Embedding Coffee on more platforms

English | [简体中文](portable-targets.zh-CN.md)

Use a compiler built from this checkout. Choose the output that matches your
host. These targets do not require a Coffee installation at run time.

## Call a function from JavaScript

Save this as `twice.cf`. No entry point or import object is required.

```coffee
def twice(v: int) -> int:
    return v + v
```

```bash
coffee2 twice.cf --target=wasm32-none -o twice.wasm
node -e 'const code = require("fs").readFileSync("twice.wasm")
const mod = new WebAssembly.Module(code)
console.log(new WebAssembly.Instance(mod).exports.twice(21n))'
```

The result is `42n`. JavaScript passes Coffee integers as BigInts. Coffee
emits the binary directly. Node is just one way to load it. This subset
supports integer functions, branches, loops, recursion and direct calls.
It exports the functions and needs no linear memory. Globals, heap operations,
floating-point interfaces, indirect calls and host imports are unsupported.
See the [executable examples](../../coffee/driver/tests/test_wasm.mjs).

## Call a function from a native host

| Target | Artifact | Who finishes the build |
|---|---|---|
| `x86_64-macos`, `aarch64-macos` | Mach-O object, minimum macOS 11 | A macOS host links against its system libraries. |
| `aarch64-windows` | ARM64 COFF object | A host linker creates the DLL or EXE. |
| `x86_64-freebsd`, `aarch64-freebsd`, `riscv64-freebsd` | FreeBSD ELF64 object | Supply the host libraries and entry point. Native FreeBSD execution is unverified. |
| `x86_64-none`, `aarch64-none`, `riscv64-none` | ELF64 object | Supply startup, layout and any referenced functions. No board support is implied. |

Compile the [example](../../coffee/driver/tests/portable/) from the repository root.
The caller imports a fixed-signature function from another object. A third
object checks the host's clocks and environment.

```bash
coffee2 coffee/driver/tests/portable/host.cf --target=aarch64-macos --emit-obj -o host.o
coffee2 coffee/driver/tests/portable/score.cf --target=aarch64-macos --emit-obj -o score.o
coffee2 library/std/tests/host/clock_env.cf -I library --target=aarch64-macos --emit-obj -o check.o
```

On an ARM64 Mac, put those files in the repository root and run the C host.
Use `x86_64-macos` throughout for Intel. A successful check exits with zero.

```bash
cc coffee/driver/tests/portable/check.c host.o score.o check.o -o check
./check
```

These nine targets require `--emit-obj` or `--emit-flat`. The [target system](../../coffee/ir/src/target_system.cf)
selects `std.platform.*` modules even during cross compilation. A missing
adapter is an import error. The driver omits the Linux syscall stub and
rejects `cf_syscall`, incremental linking, debug images and sandbox builds.
The macOS and FreeBSD adapters cover [clocks and environment variables](../../library/std/README.md).

Start with fixed-arity 64-bit integer C interfaces. ARM64 macOS and Windows
limit C calls to eight arguments and exclude varargs. Windows ARM64 rejects
frames of 4096 bytes or more and supplies no SEH unwind records. Mach-O
supports direct calls and read-only literals, with no writable globals or
function-address relocations. These are object backends only. See the
[link checks](../../coffee/driver/tools/portable-checks.sh) for host commands.
LLD is an independent test tool. The [three scalar Linux targets](../architecture/scalar-objects.md)
have their own built-in linker for Coffee objects.
