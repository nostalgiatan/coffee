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
imports are bound from the selected DLL groups. There is no startup entry
or automatic CRT initialization. Images with no absolute references
carry a relocation block containing only padding.

This mode does not create an import library,
support general vendor COFF, export writable variables, implement aliases
or forwarders, or add unwind metadata. Use host name lookup for the
exported C functions. [The loader check](pe/client.cf) passed under Wine on x64. Native Windows
runs are separate CI checks.

## Reproduction

From the source root with the seed tools on PATH and temporary storage
on disk, run in a fresh scratch directory.

```bash
mkdir -p work/test
coffee2 coffee/ld/tests/test_pe_shared.cf -I coffee/driver/src -I coffee/ir/src \
    -I coffee/ld/src -I coffee/lexer/src -j 1 --verify -o work/test/test_pe_shared
(cd work/test && ./test_pe_shared)
```

The [test](test_pe_shared.cf) compiles two real Coffee sources per
target. It parses the PE headers and directories by RVA, checks name and
ordinal ordering, local state, deterministic output and the `_getpid`
import from MSVCRT. It rejects missing directives, repeated or unknown
exports, unsupported directives, a path in place of a basename, an
invalid library selection and an unknown import. Expect negative-case
diagnostics followed by `PE shared AMD64=0 ARM64=0`.

The test retains `x86_64-probe.dll` and `aarch64-probe.dll`. On a matching
Windows host, a future loader check can resolve `alpha` and `zebra`.
The expected signed 64-bit results are 42 for `alpha()`, 10 for
`zebra(3)` and then 14 for `zebra(4)` in the same loaded instance.
