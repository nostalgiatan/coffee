# coffee/ld

The [driver](../driver/README.md) uses this linker in-process for static Linux
executables on x86-64, AArch64 and RV64. It supplies the bundled runtime and
sets the target architecture. The linker reads [ELF objects](../ir/src/elf.cf)
and indexed `ar` archives. It can also produce dynamically linked x86-64 Linux
executables when `coffee2` needs a dynamic link and `--no-cc` is set or `cc` is missing.

## Standalone cfld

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
| `src/dynlink.cf` | Dynamic loader tables, import stubs and eager binding on x86-64 Linux |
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
after GC (zero for a discarded function). The existing cache checksum
protects the record against accidental damage. This assumes the same
trusted local cache and single writer as the [build manifest](../driver/INCREMENTAL.md).

The driver hashes every current input, including runtime objects, and
checks the previous executable's contents and execute permission. With
`--time`, the following messages distinguish the two successful paths.

- `reused static output (identical objects)` means every input matched.
  The driver refreshes the manifest without rewriting the executable.
- `replayed static link (one object)` means only the changed object was
  parsed. The linker swaps live code bytes between private copies of the
  new object and the previous executable. It skips entire relocation
  fields, including both instructions of an RV64 call. The reconstructed
  object must match the old object's digest. This also checks headers,
  symbols, relocation records and sites, section sizes, dead code and all
  data. The old object file can already have been overwritten. Identical
  metadata and data preserve reachability and the original `.cf_gc1`
  compaction. The driver keeps the executable in a private byte buffer,
  expanding only the first 120 bytes for ELF header checks. It hashes the
  entire previous file while reading it. After replay it writes the packed
  bytes and computes the new digest during an exact byte-for-byte read-back
  through EOF. Only then does it save the record and publish the manifest.

This shortcut covers the compiler's marked ELF objects on the three
Linux targets. Debug links, multiple changed inputs, changed data, invalid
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
