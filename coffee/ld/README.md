# coffee/ld

The [driver](../driver/README.md) runs this linker in process to build static
Linux executables for x86-64, AArch64 and RV64. The driver supplies the bundled
runtime and selects the target architecture. The linker reads
[ELF objects](../ir/src/elf.cf) and indexed `ar` archives.

For dynamically linked Linux executables, `coffee2` can also use this linker
if you specify `--no-cc` or the system lacks `cc`.

## Development layouts

The [driver option `--dev-link`](../../docs/architecture/compilation-sessions.md#development-linking)
reserves 128-byte slots and a 64 KiB shared overflow area for static x86-64
ELF. [Function edits](src/dev_edit.cf) can redirect the stable entry and
rebind direct relative calls. [PE and Mach-O](src/placement.cf) keep
logical input order independent of physical text order. An overflowing
interior slot moves to the end. PE reuses a unit's code only after matching
its object, placement, old image and resolved targets. Mach-O still emits
fixups and page signatures. [ELF rows](src/relink.cf)
and [host receipts](../driver/src/host_layout.cf) belong to a local cache.
A failed proof discards the private edit and invokes the full linker.
The standalone `cfld` command keeps its compact layout.

## Windows shared libraries

Use `coffee2 input.cf --target=x86_64-windows --shared -o api.dll` or
pass an `.cflib` as input. The [PE linker](tests/pe-shared.md) also accepts
ARM64. It emits named function exports from one Coffee object. The
[loader test](tests/pe/client.cf) calls both forms, checks a private helper
and verifies fresh global state on reload.

### Windows x64 import archives

The Linux and Windows `cfld` commands in this checkout can also build a
deterministic import archive directly from a definition file. From the
repository root run

```sh
cfld --implib cfjit.dll coffee/jit/windows/cfjit.def -o cfjit.lib
```

The first argument must be the DLL basename from the `LIBRARY` declaration.
Use `EXPORTS` followed by one C identifier and a distinct ordinal from
1 to 65535 per line. The import objects bind by name. Ordinals are hints.
Aliases, data, unnamed exports and ARM64 import objects are unsupported.
The command does not inspect a DLL. Keep the definition file in sync with
the provider. Give the output its own path.

The [archive writer](src/ar_writer.cf) indexes both the function and its
`__imp_` pointer. The [COFF writer](src/pe_implib.cf) emits a descriptor,
two terminators and one short import object per export. Run
`python3 -B coffee/ld/tests/check_implib.py /path/to/cfld` to check the
index, malformed definitions and repeatability. Add `--msvc` in an x64
developer shell to link and run a client, or `--mingw` on Linux to check
the imports of a cross-linked executable.

### Windows x64 static archives

Run `cfld --archive -o engine.lib core.obj gates.obj` on Linux or Windows
to package ordinary AMD64 COFF objects. The [COFF indexer](src/pe_archive.cf)
collects external definitions and skips undefined symbols, auxiliary
records and local labels. The output preserves the input order and bytes.
Two builds with identical object bytes and basenames give identical archives.
Use unique basenames of up to 15 printable ASCII bytes without spaces or
colons. Give the output a separate path. BigObj, import objects and LTO
bitcode are unsupported.

This command writes a library for the final host linker. MSVC and MinGW
objects still need their matching runtime and toolchain. For the threaded
JIT, see the [Windows static host](../platform/windows/README.md#static-embedding).

## Linux shared libraries

The [shared linker](src/shared_elf.cf) behind `coffee2 --shared` takes one
Coffee `--pic` object and writes an ELF64 DSO. Its
`link_shared_elf` entry point selects the machine and ABI from the object
without changing `ld_arch`. [Portable libraries](../../docs/architecture/cflib.md)
use the same writer after code generation.

| Target | Internal calls | Address references |
|---|---|---|
| x86-64 | Direct `PLT32` calls | RIP-relative `PC32` |
| AArch64 | `CALL26` | Paired `ADR_PREL_PG_HI21` and `ADD_ABS_LO12_NC` |
| RV64 double-float ABI | `CALL_PLT` | Paired `HI20` and `LO12_I` rewritten from LUI/ADDI to PC-relative AUIPC/ADDI |

The writer checks both instructions and matching RELA records before
patching an address pair. AArch64 load segments use 64 KiB alignment,
while ADRP uses 4 KiB pages. Only public `c def` functions are exported in
`.dynsym`. Calls bind locally even for exports. The host loader resolves
calls to `malloc`, `calloc`, `realloc`, `free`, `memcpy`, `memset`, `memmove`,
`strcmp`, [`strlen`](tests/shared_cstr/README.md), [`write`](tests/shared_panic/README.md) and `exit` eagerly through writable slots. String equality uses
`strcmp`. A failed bounds check can call `exit` and terminate the host.
For six or more exports, SysV hash buckets shorten lookup chains.
Undefined imports stay outside the chains. The writer adds no DT_NEEDED entry and rejects other undefined names.
Run `bash coffee/ld/tests/shared_strings/run.sh "$TMPDIR/strings"` from the
repository root with a fresh output directory and coffee2 on PATH.

The [dynamic client](src/dynlink.cf) supports all three
Linux architectures. It supplies a glibc entry point, resolves imported
functions at startup and supports copy relocations for imported variables.
Cross builds need target libraries at link time and the matching loader at
runtime. See the [QEMU checks](../driver/tests/dynamic_elf/README.md).

## Scalar Linux targets

On Linux, `coffee2 --target=loongarch64-linux --link-objects client.o calc.o -o app`
uses the [scalar linker](src/scalar_link.cf). It also accepts `ppc64le-linux`
and `mips64el-linux` with their corresponding Coffee-generated objects.
Supply exactly one `_start`. The restricted format supports direct calls,
without archives, a runtime or a system linker. See the
[object layout and examples](../../docs/architecture/scalar-objects.md).

[Shared checks](src/ldcore.cf) cover bounded layout, symbol addresses,
relocation field widths and ARM64 branch and page offsets. Format readers
still own import resolution and addends. Only Linux ELF supports incremental
layout replay.

## Mach-O links

`coffee2 price.cf --target=aarch64-macos --shared -o libprice.dylib`
builds a library without invoking the SDK. Use `x86_64-macos` for Intel.
The writer gives it the install name `@rpath/libprice.dylib`, exports
public definitions through a [dyld trie](src/mach_exports.cf), and
signs the final image. [Native tests](tests/test_mach_shared.py) load
the library, call its exports and check that internal helpers stay private.

For a native macOS executable, the compiler tries the built-in linker
first. An import outside the supported libSystem list can select the
SDK linker. Use `--no-cc` to reject such imports instead. Building the
full SDK still requires Apple's command line tools.

The [macOS cfld](../platform/macos/sdk/cfld.cf) executable uses the same
Mach-O reader and strict final writer. It reads arguments from libSystem
and links without a compiler, shell or SDK. Run `cfld a.o b.o --emit-obj
-o part.o` to combine objects, then `cfld part.o -o app`. The
[package build](../platform/macos/package.sh) verifies the signature and
compares the linker's self-relink byte for byte.

[The Mach-O reader](src/mach_link.cf) merges matching Coffee text, literal
and direct call objects into one relocatable object for the Mac SDK.
It preserves unresolved calls and supported zero-offset function addresses
for a later link. A sibling object can supply the definition before the
system import check. The [final writer](src/mach_exe.cf)
accepts one main, read-only literals, writable globals and calls to
[53 libSystem functions](src/mach_imports.cf). dyld binds the pointer
slots at startup.

The macOS standard library uses `getenv` and `clock_gettime` for environment
and clock access. Darwin Tea uses `getcwd`, `access`, `mkdir`, `rename` and
`remove` for paths and staged output. Directory iteration still requires
the separate `tea_host` adapter. These imports alone cannot link all of Tea.

The [cross-host regression](tests/mach-imports.md#cross-host-regression)
checks these seven functions plus `malloc` and `free` in the tools fixture.
Two calls to `access` share one slot. Renaming that import to `accesX` must
reject the link. For a native check, add `tools` to the sample loop in the
[macOS instructions](tests/mach-imports.md#native-macos-ci) in a fresh writable
directory with PATH set and a working path shorter than 1024 bytes.
Expect exit 42 and no output.

Use `--no-cc` for a direct executable with an ad hoc signature. See [examples and limits](../../docs/reference/portable-targets.md#choose-the-linker).

## Win64 console executables

The [PE linker](src/pe.cf) accepts one or more AMD64 or ARM64 objects generated by
[write_coff](../ir/src/coff.cf) for the same target. The [object reader](src/pe_objects.cf)
resolves definitions across files before reachability analysis. It follows references
from `main`, lays out reachable functions, binds the selected MSVCRT, Kernel32, Shell32, Winsock 2 and
`cfjit.dll` imports, and emits a PE32+ image with base relocations.
For a [portable resource](../ir/tests/portable-drop-plan.md), the linker marks
checked client release functions before selecting the library exports. It
resolves those calls back to the client after placing the code. Unrelated
unresolved references in a portable object are rejected.
The entry stub puts standard streams in binary mode to preserve LF and Ctrl-Z.
Run `coffee2 program.cf --target=x86_64-windows --no-cc -o program.exe`.
Use `--target=aarch64-windows` for the ARM64 entry stub, import thunks
and page-relative relocations. To link separate Coffee objects, run
`coffee2 --target=x86_64-windows --link-objects score.obj entry.obj host.obj --no-cc -o demo.exe`.
Raw COFF inputs carry no Coffee library manifest. Only default CRT imports are available.
Archives, COMDAT and weak symbols are unsupported. The standalone ELF tool below does not consume COFF or Windows archives.

## Standalone cfld

On Linux, `cfld --shared price.o -o libprice.so` links one Coffee ELF
object compiled with `--pic --emit-obj`. The x86-64, AArch64 and RV64
link paths use the same checks as `coffee2 --shared`. A failed write,
including a missing output directory, returns a nonzero status.
Executable and archive links default to the native Linux architecture.
Select a cross target with `--target=x86_64-linux`, `--target=aarch64-linux`
or `--target=riscv64-linux`. A shared link detects the architecture from
the object and checks any explicit target against it.

Build the x86-64 command from the repository root after [bootstrap](../driver/README.md#bootstrap-on-linux).
For the example, use a `prog.cf` whose `main` simply returns an integer.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee2 coffee/ld/src/main.cf -I coffee/ld/src -I coffee/ir/src \
    -I coffee/driver/src -I coffee/lexer/src -j 1 -o "$W/cfld"
coffee2 prog.cf --emit-obj -o "$W/prog.o"
"$W/cfld" "$W/prog.o" -o "$W/prog"
```

`cfld` adds `_start` and the `cf_syscall` stub when needed. Supply any other
runtime definitions as inputs. Use `coffee2 --static` to include the bundled
runtime automatically. For `cfld`, `-L dir` adds a search directory and `-lname`
looks for `libname.a` by default. Place `--dynamic` before `-lname` to search for
a shared library instead. `-g` retains a symbol table for static executables.

## Layout

| file | what |
|---|---|
| `src/link.cf` | `Linker`: reading objects/archives, symbol resolution, layout, `build_image`, `apply_relocs` |
| `src/exe.cf` | `link_exe`: the ELF64 executable around the image (headers, segments, entry) |
| `src/relink.cf` | Static incremental links, recorded function positions and relocation-safe text replacement |
| `src/dynlink.cf` | Dynamic loader tables, import stubs and eager binding on Linux x86-64, AArch64 and RV64 |
| `src/shared_elf.cf` | Linux ELF shared libraries for x86-64, AArch64 and RV64 |
| `src/dwarf.cf`, `src/dwcore.cf`, `src/addwarf.cf` | DWARF generation and post-link debug information |
| `src/main.cf`, `src/args.cf` | the `cfld` command |
| `src/col.cf` | growable integer columns, little-endian reads/writes |
| `kit/kit.cf` | for the tests: writer of arbitrary objects (`Mk`) and archives (`Ar`), run a program |

## The two halves

`Linker.layout` + `build_image` produce a flat memory image (`Txt`) whose addresses are `rva`s from
the load address. `linker.apply_relocs(&mut mem, base)` patches it for any `base`. The latter touches no
file, so a JIT can use it: add objects, `layout`, `build_image`, `apply_relocs` with the address the
image was mapped at (`tests/test_image.cf` does this for two bases). `link_exe` is the file writer
on top: it applies the relocations for `0x400000` and cuts the image into `PT_LOAD` pieces
(text, rodata + GOT, data + bss; each starts at the same offset modulo the page size in the file
and in memory, so the file has no page padding).

The image uses one zeroed buffer of the size computed by layout.
`build_image` reads the offsets and length once per nonempty file-backed
section and copies it with checked buffer accesses. [The image test](tests/test_image.cf)
checks the complete image, including zero padding and BSS. After
relocation, [pack_segments](src/exe.cf) moves segments toward the start
in file order, clears alignment gaps and omits memory-only BSS.
[The packing test](tests/test_pack.cf) compares overlapping moves against a
fresh file and checks appending symbol data.

## Incremental static links

After a build manifest miss, [the driver](../driver/src/incr_hit.cf)
can reuse the last successful self-contained static link. The optional
`build.relink` record lives in the incremental cache. It binds the compiler
and command context, ordered object paths, output path, executable bytes
and each original input's bytes to the layout. The linker records each
object's size, the end of its code area and one file offset per function
after GC (zero for a discarded function). For each discarded function of
1 to 64 bytes with an empty relocation table, the row also saves its index,
object offset, length and original bytes. The upper 16 bits of the function
count hold the number of these snapshots following the position table.
Older rows have no snapshots. Older readers reject extended rows because
the combined count exceeds the ELF section limit. The existing cache checksum
protects the record against accidental damage. This assumes the same
trusted local cache and single writer as the [build manifest](../driver/INCREMENTAL.md).

Bit 15 of the low half of the count marks a live string table. It follows
the small discarded-function snapshots. The table records the original
pool size, first packed file offset and number of entries, then the
original offset and length of each live record. Each field is a u32.
The linker records these positions only when preparing an incremental
layout. It recomputes the live set on the changed object before replay.
The 256-byte reserved prefix, length words and terminating NULs stay
fixed. Only equal-length payloads in the checked read-only segment can
change. A code-only change leaves the read-only write range untouched.

With `--link-modules`, [several changed libraries](../driver/tests/test_unit_relink_many.md)
can replay against one image. A single pass validates the rows in order.
The driver verifies the entire staged executable before publishing it by
rename. The same ordered checks apply to `--modules` and `--incremental`
source builds. Multi-object updates stage the entire image before the rename.

The driver hashes every current input, including runtime objects, and
checks the previous executable's contents and execute permission. With
`--time`, the following messages distinguish the two successful paths.

- `reused static output (identical objects)` means every input matched.
  The driver refreshes the manifest without rewriting the executable.
- `replayed static link (one object)` or `replayed static link (N objects)`
  means only the changed objects were parsed. The linker swaps live code and eligible string payloads between private copies of the
  new object and the previous executable. It skips entire relocation
  fields, including both instructions of an RV64 call. For a saved function,
  replay checks the zero destination, section offset, size and empty RELA
  table before swapping bytes between the object and the private record.
  This leaves the image untouched for that function and prepares the next
  snapshot. Changes to other discarded code still force a full link.
  The reconstructed
  object must match the old object's digest. This also checks headers,
  symbols, relocation records and sites, section sizes, dead code and all
  data. The old object file can already have been overwritten. Identical
  relocations and record boundaries preserve reachability and the original `.cf_gc1`
  compaction. The driver keeps the executable in a private byte buffer,
  expanding only the first 120 bytes for ELF header checks. It verifies the entire
  previous file using a digest over ordered 64 KiB block hashes. Replay
  writes through the last affected byte, leaves the suffix in place and
  compares the entire file through EOF. Only blocks overlapping the changed
  span need a new hash. Only then does the driver publish the manifest.

This shortcut covers the compiler's marked ELF objects on the three
Linux targets. Debug links, changes to other data, invalid
records, missing or modified output, and any failed proof take the normal
link path. The standalone linker and dynamic links use their usual paths.
See [the layout tests](tests/test_relink.cf) and [driver regression
tests](../driver/tests/test_incremental_relink.cf). Run the latter with
the integrated `coffee2` first in `PATH`.

## What works

- Sections are joined into four groups by flags: text, rodata (read-only, with the GOT), data, bss.
- x86-64 relocations include `R_X86_64_64`, `PC32`, `PLT32`, `GOTPCREL`, `GOTPCRELX`,
  `REX_GOTPCRELX`, `32`, `32S` and `PC64`. [link.cf](src/link.cf) also handles
  AArch64 and RISC-V relocations emitted by the compiler.
- Symbols: global, weak (strong wins in either order), local, section, absolute, common (merged,
  the larger wins); duplicate and undefined names are errors.
- Archives with a symbol index: members are pulled in until nothing is needed, in command-line order
  (tested against the glibc `libc.a` index: only the pulling, not a working link).

## Dropping what nothing reaches

The compiler writes a `.text.<name>` section and its relocations per function.
`link_exe` calls `Linker.gc(entry)` before layout. It follows relocations from
`_start` and allocated data, using the resolved definition even across objects.
The driver also passes `-Wl,--gc-sections` to `cc` for function collection.

The compiler's [ELF writer](../ir/src/elf.cf) appends an empty, non-allocated
`.cf_gc1` section (72 bytes including its name and header). This opts the
object into two extra steps in the built-in linker. The marker describes
the current section and symbol numbering. Old objects, generic `write_elf`
inputs and external objects without the marker keep their data intact.

- Section 2 starts with the 256-byte zero block for undefined aggregates,
  then records of eight length bytes, text and a trailing NUL. Each live
  reference to local symbol 1 keeps the entire addressed record, including
  shared literals and interior addresses. The linker moves records in input
  order and adjusts each live addend by the distance moved. It accounts for
  x86-64 PC32's four-byte bias and both halves of AArch64 ADRP/ADD and
  RV64 HI20/LO12_I. An unknown reference form or invalid record keeps the pool.
- Section 8 holds independent zero-initialized globals. If any are dead, the
  linker reassigns live storage in symbol order with eight-byte alignment
  and excludes dead definitions from the debug symbol table. Stores in
  reachable `main` or `cf_init` count as references. Initializers still run.

Calling `layout` without GC leaves the inputs unchanged. Collection happens
after archive selection and undefined-symbol checks. See [function tests](tests/test_gc.cf),
[data tests](tests/test_data_gc.cf) and the [Coffee benchmark](bench/data_gc.cf).

### Measuring data collection

Build the benchmark from the repository root using a compiler with the new
ELF writer. Use an empty scratch directory in `TMPDIR` on disk. The tool writes
fixtures and the two linked files `before` and `after` in its working directory.

```bash
coffee2 coffee/ld/bench/data_gc.cf -I coffee/ld/src -I coffee/ir/src \
    -I coffee/driver/src -I coffee/lexer/src -j 1 -O1 --static -o "$TMPDIR/data_gc"
(
    cd "$TMPDIR" && ./data_gc prepare
    for f in runtime dead lib caller; do
        coffee2 "$f.cf" -j 1 -O1 --emit-obj -o "$f.o" || exit 1
    done
    ./data_gc dead.o runtime.o
    ./data_gc lib.o caller.o
)
```

For a compiler measurement, pass its whole-program `--emit-obj` output
and `runtime.o`. Both runs use identical x86-64 objects and the same text GC.
The benchmark disables only the pool pass for `before`. It reports median
`link_exe` time over seven alternating pairs after warm-up, excluding object
reading, parsing and file writing.

## Not yet (for linking against glibc's `libc.a` / `-l` libraries)

- TLS sections and relocations, IFUNC (`R_X86_64_IRELATIVE`), `.init_array`/`.fini_array` and the
  `__init_array_start`-style linker-defined symbols, `_GLOBAL_OFFSET_TABLE_`, `__ehdr_start`.
- `crt1.o`/`crti.o`/`crtn.o` and `libgcc.a`, general linker scripts.
- `COMDAT`/`.group`, `SHF_MERGE` string merging, `.eh_frame_hdr`.
- Relaxation of GOTPCREL.

## Tests

With the environment above, run from the repository root.

```bash
(cd coffee/ld && tea test --compiler "$W/coffee2" -j 1)
```

The test include paths come from [coffee.toml](coffee.toml). Tests cover object
and archive handling, relocation at different bases, section collection and
the exit status of linked programs.

[Cross-target shared library tests](tests/test_shared_cross.cf) build real
AArch64 and RV64 PIC objects, decode the patched instructions and reject
malformed relocations and imports. When the corresponding QEMU user emulator
is installed, a static Coffee guest also maps the unchanged DSO at two
addresses and calls the same export in each copy to check independent state.
This exercises position independence without a guest C library. The
[x86-64 test](tests/test_shared_elf.cf) also exercises `dlopen` and a
`--no-cc` client on an x86-64 host.
