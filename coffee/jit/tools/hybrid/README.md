# Linking Coffee AOT code and JIT plugins

Use a native object for a stable implementation and load a Coffee module
for the part that changes. The [example host](host.c) links two objects.
[caller.cf](caller.cf) enters the JIT through `cfjit_call_i64v`.
[plugin.cf](plugin.cf) calls [provider.cf](provider.cf) through host
registrations. The call returns through the same checked boundary. The
host also exercises a floating-point import.

## Generate a provider

From this directory, use Python 3 and a matching Coffee build.
The last argument names a **new** directory.

```sh
python3 -B hybrid.py /path/to/coffee2 provider.cf generated
/path/to/coffee2 plugin.cf -I generated -j 1 --verify --emit-lib=runtime -o plugin.cflib
```

Pass the same `--target=x86_64-windows`, `--target=aarch64-macos` or
other native target to both commands for cross compilation.

| Generated file | Use |
|---|---|
| `hybrid_provider.o` | Link into the host with the target C linker. Windows uses COFF with the same file suffix. |
| `hybrid_imports.h` | Include alongside [cfjit.h](../../include/cfjit.h). Call `hybrid_register(ctx)` before loading plugins. |
| `hybrid_imports.json` | Inspect the target, original name, ABI-qualified import name and checked signature. The tool also prints this manifest. |
| `hybrid_imports.cfc` | Coffee declarations for the ABI-qualified names. |
| `hybrid_api.cf` | Import the original names through these typed wrappers. |

Use a self-contained provider with one top-level `c def` signature per
line and names valid in both C and Coffee. The supported interfaces are
0–8 `int` parameters returning `int` or `void`, and 0–4 `float` parameters
returning `float`. Use a separate adapter for mixed signatures, narrower
types, pointers, ownership transfers, conditional exports or classes.
The generator checks each proposed signature with `coffee2 --check-lib`
against a runtime build of the same source snapshot. It then compiles the
native object and emits the binding files together.

Use all the generated files from one build. The linker only sees names.
For example, changing `aot_price` from one to two integers changes the JIT
import from `hybrid_i64_1_aot_price` to `hybrid_i64_2_aot_price`.
An old plugin will fail to load if its old import is absent. A handwritten
declaration can still misstate the ABI. Only load trusted modules.

## Lifetime and error handling

Create a fresh managed owner and register the provider once. Registration
is sequential. On failure close that owner and report the error. Keep the
object linked for the lifetime of all contexts using its functions. An
ordinary registration makes no promise about parallel safety. Coordinate
shared mutable AOT state across contexts yourself.

The reverse entry in `caller.cf` borrows its output slot only during the
call. Test its return status before reading the value. Calls resolve the
current module by name and check its argument and return types. A missing
entry after unload leaves the output unchanged. Stop callers before closing
the owner and check the result of `cfjit_close`.

## Run the example

Use the threaded library for the same platform and Coffee revision.
Linux and macOS use a system C compiler. Windows uses an x64 MSVC developer
shell and requires the matching `cfjit.lib` beside `cfjit.dll`.

```sh
python3 -B check.py /path/to/coffee2 /path/to/libcfjit.so
python3 -B check.py /path/to/coffee2 /path/to/libcfjit.dylib
python.exe -B check.py C:/build/coffee2.exe C:/build/cfjit.dll
```

For separate build and native runners, transfer the complete prepared
directory between the two steps. Verify its integrity before linking.

```sh
python3 -B check.py /path/to/coffee2 prepared --prepare aarch64-macos
python3 -B check.py prepared /path/to/libcfjit.dylib
```

The check rejects unsupported interfaces, missing registrations and a
stale plugin built against the previous signature. It then checks integer
and floating-point results, signature rejection, unloading and cleanup.
