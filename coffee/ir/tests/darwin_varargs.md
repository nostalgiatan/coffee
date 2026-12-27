# Darwin ARM64 variadic C calls

On the build host, [the Coffee test](test_darwin_varargs.cf) checks the ARM64
call instructions produced by lowering the source at both optimization settings.
It also uses the ARM64 backend to replay a macOS runtime library built for Intel.

The C declaration reader removes the trailing `args: object` marker. For
macOS, `CCall.ty` stores the remaining parameter count and `CCall.c` is
`ccall_darwin_varargs()` (2). Both macOS CPUs write this metadata because
a runtime library can move between them. Rebuild older macOS libraries
containing variadic calls before targeting ARM64. The old marker (1)
lacks a reliable count, so the ARM64 macOS backend rejects it.

The supported subset has one to eight fixed scalar parameters. Integers
of 32 or 64 bits and pointers use x0 through x7. Single and double precision
values use v0 through v7. The result can be any of these scalars or void.
Unnamed arguments must already be 32- or 64-bit integers, pointers or
doubles. They use consecutive eight-byte slots starting at the call-time
stack pointer. Padding follows the last slot to keep sp 16-byte aligned.

For an object-level check, run the following from the repository root with
the rebuilt compiler and a writable output directory in `W`.

```bash
"$W/coffee2" library/std/src/platform/macos/files.cf -I library \
    --target=aarch64-macos --emit-obj --verify -O1 -j 1 -o "$W/files.o"
llvm-objdump -dr "$W/files.o"
```

Both calls should have a branch relocation to `_open` with the path in
x0 and flags in x1. Only the O_CREAT branch should put 438 (0666) at
`[sp]` and restore the extra 16 bytes after the call. Run
[the file mode test](../../../library/std/tests/test_file_modes.cf) on a
Mac to check file operations against the system library.
