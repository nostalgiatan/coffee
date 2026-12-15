# SDK-free libSystem calls

The built-in macOS executable linker accepts Coffee objects and resolves
local definitions first. Its [function list](../src/mach_imports.cf) covers
`puts`, `putchar`, `strlen`, `strcmp`, `strncmp`, `malloc`, `calloc`, `realloc`,
`free`, `memcpy`, `memmove`, `memset`, `memcmp`, `exit`, `abort`, `open`, `close`,
`read`, `write`, `getattrlist`, `unlink`, `getenv`, `clock_gettime`, `getcwd`,
`access`, `mkdir`, `rmdir`, `rename` and `remove`. On Apple Silicon, `open` passes its
optional creation mode on the stack. See the [Darwin ABI tests](../../ir/tests/darwin_varargs.md).
The caller
must use the correct C ABI. Objects carry no function signatures.

Direct calls use external PC-relative branches with zero inline addends.
The supported instructions are x86-64 `E8 rel32` and ARM64 `BL` or tail `B`.
Calls share a stub per symbol. At launch dyld binds its writable pointer
to dependency 1, `/usr/lib/libSystem.B.dylib`.

The executable APIs `link_mach_executable` and `link_mach_units` also accept
zero-offset function addresses in Coffee closed units. To pass a callback
or invoke it indirectly, the linker loads the bound pointer from that same
GOT slot. It replaces RIP-relative LEA with MOV on x86-64 and ADRP/ADD
with ADRP/LDR on ARM64, preserving instruction size and destination register.
Local definitions still use their original address instructions.
Unknown imports, nonzero import offsets and malformed pairs fail the link.

This is an object-level feature. File-based partial links, including the
merge before `--link-objects --no-cc`, still require address definitions.
The source front end does not generally lower a C name as a Coffee callback.
[test_mach_callback.cf](test_mach_callback.cf) uses the Coffee object writer
to generate a tail call through a pointer to `strlen` on a 42-byte string.
It checks both single and merged images, including the second GOT slot,
bind names and indirect jump. Native execution should return 42.

## Cross-host regression

From the source root with a writable scratch directory on disk and
`coffee2` on PATH, run [test_mach_exe.cf](test_mach_exe.cf).

```bash
mkdir -p "$TMPDIR/mach-exe"
coffee2 coffee/ld/tests/test_mach_exe.cf -O0 --verify -j 1 \
    -I coffee/ld/src -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src \
    -o "$TMPDIR/mach-exe/test_mach_exe"
(cd "$TMPDIR/mach-exe" && ./test_mach_exe)
```

Expect one PASS per target and diagnostics for intentionally invalid inputs.
The test checks call destinations, stub instructions, bind opcodes, symbol
indices, section addresses and signature slots. For an independent view run
`llvm-objdump --macho --bind --indirect-symbols --section=__stubs` on an image.

## Native macOS CI

On Intel and Apple Silicon, use the matching target and a driver built
from this checkout. Run in the regression output directory. Verify the
original signatures before launch. Both programs must return 42.

```bash
set -eu
case "$(uname -m)" in
    arm64) target=aarch64-macos ;;
    x86_64) target=x86_64-macos ;;
    *) exit 1 ;;
esac
printf 'Coffee\n!\n' > expected
for sample in import heap; do
    coffee2 "mach_$sample.cf" --target="$target" --no-cc -O0 --verify -j 1 -o "$sample-app"
    codesign --verify --strict --verbose "./$sample-app"
    status=0
    "./$sample-app" > actual || status=$?
    test "$status" -eq 42
    if test "$sample" = import; then
        cmp expected actual
    else
        test ! -s actual
    fi
done
```

Also exercise `--link-objects --no-cc` with a local definition of `puts`.
Only `_strlen` should remain imported. Run the CFL2 owning-class client
on both architectures to cover compiler-generated allocation, copy and free.
