<a id="如何让-coffee-程序调用自己的-c-库"></a>

# Call a function from a C library

[简体中文](link-a-c-library.zh-CN.md)

Build a small C library on Linux and call `twice(21)` from Coffee. If the link
succeeds, the program prints `42`. Follow the [build guide](build-the-compiler.md) to set
`PATH` and the temporary directory. Start in an empty directory on the
project disk and save this function as `greet.c`.

```c
int twice(int x) { return x * 2; }
```

If you already have a `.cfc` file and a matching object or archive, see
[Tea's guide to local static libraries](../../coffee/tea/NATIVE_DEPS.md).
You can also pass `-I path/to/greet.cfc` directly to `coffee2` to select
the declaration file and its static library.

<a id="写-cfc-文件"></a>

## Declare the function in a `.cfc` file

Coffee reads the function signature from `greet.cfc` when you import
`twice`. Create this file next to `greet.c`. Write one declaration per
line using Coffee types.

```coffee
c def twice(x: int(4)+) -> int(4)+:
```

`int(4)+` is a signed four-byte integer. It matches C's `int` on these
targets.

If you have a header named `greet.h` that declares `int twice(int x);`,
you can generate `greet.cfc` from it.

```bash
coffee2 -c greet.h -j 1
```

Review the generated file before using it. The generator reads plain text,
skipping preprocessing, macro expansion and `#include` files. It represents
structs as opaque types such as `type Name: object` and marks functions it
can't express with `# skipped` comments. For more examples of handwritten
declarations, see [`libc.cfc`](../../library/cfc/libc.cfc).

To call Coffee from C, run `coffee2 --have-c lib.cf -j 1 --emit-obj`.
This writes `lib.cf.o` and a header, `lib.h`, for the `c def` functions
with bodies in `lib.cf`. Include `lib.h` in your C program and link it
with `cc main.c lib.cf.o`.

<a id="放在编译器找得到的位置"></a>

## Put the library where Coffee can find it

Keep the library next to `greet.cfc`. The driver looks for `greet.cfc`
in the directory of the file that imports it, then in each `-I` directory
in command-line order. It then checks the `lib/` subdirectory of each
of those directories in the same order.

When linking with the system toolchain, the driver passes the directory
to `cc` as both a library search path (`-L`) and a runtime search path
(rpath). It also passes `-lgreet` to select the library.

<a id="在程序里使用"></a>

## Call the function from Coffee

Save this program as `use_c.cf` in the same directory. The second import
tells Coffee to look up `twice` in `greet.cfc`.

```coffee
from libc import write of c
from greet import twice of c

def main() -> int:
    let value = twice(21)
    let line = f"{value}\n"
    write(1, line, len(line))
    return 0
```

<a id="编译并运行"></a>

## Build and run with a shared library

```bash
cc -shared -fPIC -o libgreet.so greet.c
coffee2 use_c.cf -j 1 -o use_c
./use_c
```

You should see `42`.

<a id="用内置链接器静态链接"></a>

## Link statically with the built-in linker

Put `greet.o` or `libgreet.a` next to `greet.cfc`. Here `cc` compiles
the C function and Coffee's built-in linker, `cfld`, links the program.

```bash
cc -c greet.c -o greet.o
coffee2 use_c.cf -j 1 --static -o use_static
./use_static
```

You should see `42` again. On x86-64, AArch64 and RISC-V Linux, Coffee
tries static linking automatically when every external library has an
object or archive and the imports require no functions from the host C
library.

`--static` requests static linking. If the program also qualifies for
automatic static linking, the driver can still fall back to dynamic
linking on failure. To require a static link for this example, add
`-I greet.cfc`. This selects `greet.o` first, then `libgreet.a` if
the object is absent, and disables fallback.

When cross-compiling, build the C object for the same target as the
Coffee program. Run these commands in a separate copy of the example
directory to keep the native `greet.o`.

```bash
clang --target=riscv64-linux-gnu -ffreestanding -O1 -c greet.c -o greet.o
coffee2 use_c.cf -j 1 --target=riscv64-linux --static -o use.rv64
```

For an example that passes a callback to a library, see
[`test_static_lib.cf`](../../coffee/driver/tests/test_static_lib.cf).

<a id="选择动态链接"></a>

## Choose a dynamic linker

If you have only a shared library or need a function such as `printf`
that the bundled runtime lacks, the driver normally links with the system
`cc`. Add `--dynamic` to skip the automatic static link. For Linux cross-compilation,
the driver has no automatic way to select a cross-compiler. Use
`--emit-obj` and link the object with the target toolchain yourself.

On x86-64 Linux, `cfld` can also link against shared libraries, including
glibc and libm. The driver uses it for dynamic linking when `cc` is
unavailable. To select it explicitly, run
`coffee2 use_c.cf -j 1 --no-cc -o use_c` with just `libgreet.so` and
`greet.cfc` for the library.

- **Library lookup.** `cfld` searches the `.cfc` directories first, then
  system library directories. It accepts names such as `libz.so` and
  `libz.so.1`. It records only the libraries the program uses in
  `DT_NEEDED` and writes the absolute paths of the `.cfc` directories
  to `DT_RUNPATH`. You can run the example without setting `LD_LIBRARY_PATH`.
- **Startup.** `PT_INTERP` names the dynamic loader. Each imported
  function gets a jump stub and a global offset table (GOT) slot.
  `BIND_NOW` tells the loader to resolve them all at startup. The entry
  point calls `__libc_start_main`.
- **Library variables.** C objects built without position-independent
  code can refer directly to `stdout` or `environ` through
  `R_X86_64_PC32` relocations. A copy relocation places the variable
  in the executable's `.bss`. Aliases at the same address, such as
  `environ` and `__environ`, share one copy. The executable exports
  those names in its dynamic symbol table so the library uses the same
  copy.

Incremental builds (`--incremental`) support both linking paths. The
built-in Linux dynamic linker supports only x86-64. It binds the default
symbol version and doesn't support explicit versions or thread-local
symbols (`R_X86_64_GOTTPOFF`). C code can still use `errno` through
`__errno_location()`.

See [`test_dynamic_nocc.cf`](../../coffee/driver/tests/test_dynamic_nocc.cf)
for examples using `printf`, `sqrt` and a local shared library. In an
earlier bootstrap check, a compiler linked with `--no-cc` also produced
byte-for-byte identical output.

<a id="注意"></a>

## Troubleshoot imports and linking

- If a function name already appears in Coffee's built-in libc or libm
  tables, Coffee keeps the built-in signature.
- If Coffee finds the declaration but the library is missing, the build
  normally fails at link time. An explicit `-I greet.cfc` binding checks
  for the matching object or archive up front.

<a id="相关"></a>

## Related reading

- [Compiler command-line options](../reference/cli.md)
