# Single-object Windows DLLs

Pass `--shared` to the full driver to build a DLL. The driver builds the
COFF object in memory without MinGW, an SDK or an import library. Supply
a source file or a portable library with explicit `c def` exports.

```bash
coffee2 api.cf --target=x86_64-windows --shared -o api.dll
coffee2 api.cflib --target=aarch64-windows --shared -o api-arm64.dll
bash coffee/ld/tests/pe/build.sh coffee2 target/check-dll x86_64-windows
```

Run `pe-client.exe` from the output directory on the matching host.
It calls exports, checks private symbol visibility, unloads the provider
and verifies that a new load starts with fresh global state.

[pe_shared.cf](../src/pe_shared.cf) provides an in-process linker for
AMD64 and ARM64 Coffee COFF. Compile the input with
`coffee2 --target=x86_64-windows --pic --emit-obj -j 1 source.cf -o source.obj`
or choose `aarch64-windows`. Given the object bytes in a local `Txt`,
a caller can use the default CRT import set as follows.

```coffee
from pe_shared import link_shared_pe
from pe import pe_libraries
from txt import txt_of, new_txt

let image = link_shared_pe(&obj, &txt_of("sample.dll"), pe_libraries(&new_txt()))
```

Supply a printable ASCII basename. A caller with library metadata should
pass its existing `pe_libraries` result. A diagnostic and empty result
indicate failure. The machine comes from the object header.

The linker reads the Coffee writer's space-terminated `/EXPORT:name`
records in the final `.drectve` section. Each name must identify a
defined function. The export directory sits at the end of read-only
data. Name pointers are byte-sorted, with ordinal base one. Use names
for lookup since the ordinals can change when adding new exports.
Private helpers reachable from exports are linked locally. Only reachable
imports are bound from the selected DLL groups. By default AddressOfEntryPoint stays zero. No automatic
CRT initialization runs. Images with no absolute references
carry a relocation block containing only padding.

This mode does not create an import library,
support general vendor COFF, export writable variables, implement aliases
or forwarders, or add unwind metadata. Use host name lookup for the
exported C functions. [The loader check](pe/client.cf) passed under Wine on x64. Native Windows
runs are separate CI checks.

## Choose the Windows C runtime

Windows `--shared` builds use `msvcrt.dll` by default. Passing
`--dll-crt=msvcrt` produces the same image. To select the Universal CRT,
use the following command on either Windows target.

```bash
coffee2 api.cf --target=x86_64-windows --shared --dll-crt=ucrtbase -o api.dll
```

The built-in linker directs all reachable CRT imports to `ucrtbase.dll`.
The current list is `malloc`, `calloc`, `realloc`, `free`, `memcpy`,
`memmove`, `memset`, `memcmp`, `strcmp`, `exit`, `fflush` and `_write`
(including Coffee's `write` spelling).

With `--dll-crt=ucrt-heap`, only `malloc`, `calloc`, `realloc` and
`free` resolve to `ucrtbase.dll`. The remaining eight functions use
`msvcrt.dll`. This keeps allocation, resizing and release together
while retaining the existing memory copy, comparison and I/O routines.

Both opt-in modes reject other reachable CRT imports, including
`strdup` (resolved as `_strdup`), which would introduce another source of
owned allocations. The linker adds no CRT descriptor for an unused group.

This flag applies only to direct imports of this DLL. The host and other
libraries can use different allocators. Keep allocation and release in
the same module and avoid passing CRT file handles across that boundary.

## Select a loader callback and public ABI

```bash
coffee2 coffee/ld/tests/pe/lifecycle.cf -I coffee/ld/tests/pe --shared --target=x86_64-windows \
    --dll-entry=DllMain --dll-def=coffee/ld/tests/pe/lifecycle.def -o lifecycle.dll
```

Both options are independent. The entry must be a defined
`c def DllMain(module: int, reason: int(4), reserved: int) -> int(4)`
with the chosen name. The driver checks its lowered signature. Windows
runs the callback under the loader lock. Return 1 for successful attach.
Avoid thread creation, waiting, library loads and calls to user code.
The [example](pe/lifecycle.cf) records explicit detach using memory
owned by its host. The entry remains private and must stay out of the
definition file.

`--dll-def` accepts a strict subset of module definition files. An optional
`LIBRARY` must match the output basename. Write `EXPORTS` on a separate
line followed by one `name @ordinal` per line. Spaces, tabs, CRLF and
semicolon comments are accepted. Each function must already be a public
C definition. Both names and decimal ordinals (1–65535) must be unique.
There must be at least one export. Only these functions and the optional
entry serve as linker roots. Omitted dependencies remain callable internally.
The address table retains gaps as zeros while the name table stays sorted.
Hosts should only query assigned ordinals or use named lookup.

### What the compiler skips

When building an x86-64 Windows DLL from source, the driver reads the
definition file once. After type, ownership and optimization passes, it
starts from the selected functions and any loader callback. It follows
direct calls, function addresses, clone and drop glue, and implicit
runtime calls. Every body still goes through legalization. The compiler
verifies omitted bodies and skips their machine code. The linker checks
the actual COFF exports and resolves references as usual.

Use `--time` to see how many functions skipped code generation. ARM64,
portable library inputs, builds without an export list and full diagnostic
modes such as `--stats` keep the full backend path. So do ambiguous or
incomplete function maps. The test script compares a one-export DLL with
the full `--stats` build byte for byte. The loader test also calls two
callbacks from another source file and checks their enclosing objects
were dropped exactly once.

## Reproduction

From the source root with the seed tools on PATH and temporary storage
on disk, run in a fresh scratch directory.

```bash
mkdir -p work/test
coffee2 coffee/ld/tests/test_pe_shared.cf -I coffee/driver/src -I coffee/ir/src \
    -I coffee/ld/src -I coffee/lexer/src -j 1 --verify -o work/test/test_pe_shared
(cd work/test && ./test_pe_shared)
```

The [test](test_pe_shared.cf) compiles three Coffee sources per
target. It parses the PE headers and directories by RVA, checks name and
ordinal ordering, local state, deterministic output and the `_getpid`
import from MSVCRT. It verifies the twelve symbols across both import
tables in `ucrt-heap` mode. It rejects missing directives, repeated or unknown
exports, unsupported directives, a path in place of a basename, an
invalid library selection and an unknown import. Expect negative-case
diagnostics followed by `PE shared AMD64=0 ARM64=0`.

The test retains `x86_64-probe.dll` and `aarch64-probe.dll`. For live
loader checks on Windows, build and run `pe-client.exe` as described above.
