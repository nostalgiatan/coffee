# Load Coffee source from memory

The threaded builds in this checkout include `cfjit_load_source` on Linux,
macOS and Windows. The v0.13.1 release packages lack the symbol. When
loading a library dynamically, check both `CFJIT_CAP_SOURCE` and the export.
The standalone Linux `cfjit.o` lacks this feature.

Use `cfjit_owner_new` for managed compilation. A load parses, checks and
lowers the whole unit. The normal [managed loader](../../../docs/reference/managed-runtime.md#entry-driven-compilation)
then selects which bodies to decode and compile to machine code. Ordinary
contexts created by `cfjit_new` compile everything before returning.

Each threaded loader reserves its context for the edit. Different contexts
can parse, check and lower their input concurrently in the default library.
Each calling thread has its own diagnostic buffer. The library fixes the
target at startup. With strength reduction disabled, the optimizer leaves
its shared pass flags untouched. Nonzero strength modes, file-backed
diagnostics or JSON diagnostics still require the compiler lock after
parsing. The loader releases that lock before scheduling native code.
Other contexts can continue executing. A failed compilation leaves the
previous modules and their bindings intact.

To exercise concurrent managed owners, pass the shared library to
[check_source.py](../tests/check_source.py).

```sh
python3 -B coffee/jit/tests/check_source.py ./lib/libcfjit.so
```

## Optional Win64 serial DLL

Build from the repository root with a compiler built from this checkout.

```powershell
python -B coffee/jit/tools/build-serial.py --compiler ./coffee2.exe --output out/source --source --smoke
```

Ship `out/source/cfjit-serial.dll` to the host. The optional build exposes
the thirteen serial functions and `cfjit_load_source` at ordinal 54. The
default serial build omits the front end. Use separate output directories
when building both. The smoke test clears PATH before loading the DLL.
The host needs neither a compiler executable nor temporary source files.

Serialize calls across **all** contexts in the serial DLL and avoid
reentering it from callbacks.

## Host contract

Compile **trusted** code only. Source compilation runs in the host, with
no timeout or sandbox, even on a threaded build. If compilation needs
supervision, use a separate process to produce a runtime CFLIB first.
For example, use the [Windows worker](../README.md#windows-x86-64-preview)
to execute that module. The CLI worker inherits the host's OS permissions.

The [C declaration](../include/cfjit.h) accepts a single Coffee unit
of 1 to 1,048,576 bytes. Exclude the string terminator from the length.
An embedded NUL fails compilation. Use self-contained
functions. For imports, C declarations and projects with several files,
compile a CFLIB ahead of time and use `cfjit_load`. Check `CFJIT_CAP_SOURCE`
before looking up the optional symbol dynamically.

Even a unit without imports can need host functions. For example, on
Windows a function using `new_buf` can require `calloc` and `free`. Register
the required functions with `cfjit_register` before loading the unit and
keep them valid for its lifetime. Use a matching allocator and deallocator.
An unresolved function produces a link error. The loader never starts a
compiler or worker to supply it.

```c
#include "cfjit.h"
#include <stdio.h>

int run(void) {
    static const char unit[] =
        "c def add(a: int, b: int) -> int:\n    return a + b\n";
    char err[512] = {0};
    int64_t args[] = {40, 2}, result = 0;
    cfjit_ctx h = cfjit_new();
    if (h <= 0) return 1;
    int64_t mod = cfjit_load_source(h, unit, sizeof(unit) - 1, err, sizeof(err));
    int failed = mod <= 0 ||
        cfjit_call_i64v(h, "add", args, 2, &result, err, sizeof(err)) != 0;
    if (failed) fprintf(stderr, "%s\n", err);
    return cfjit_close(h) != 0 || failed || result != 42;
}
```

The source buffer can be released as soon as the call returns. Use a
separate writable buffer for diagnostics or pass `NULL, 0`. Diagnostics may
be truncated to leave room for a NUL. A positive result is a module handle
owned by the context. Unload it with `cfjit_unload` or close the context
before unloading the library. A failed compilation returns `-101` and leaves
the context usable. Invalid arguments and loader failures use the regular
load error codes.

The compiler runs scope, type and ownership checks and lowers at level 1.
It serializes runtime CFLIB in memory and passes the bytes to the same
verifier, linker and publication path as a prebuilt module. This costs an
extra encode and decode. Reuse the module and bind hot integer entries once
with `cfjit_bind_i64`. A binding expires on unload or replacement.

For a separate diagnostic build, [record the serial JIT phases](trace.md)
with `--trace`. Combine it with `--source` to include front-end timing.
