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

The image uses one zeroed buffer of the size computed by layout. After
relocation, [pack_segments](src/exe.cf) moves segments toward the start
in file order, clears alignment gaps and omits memory-only BSS.
[The packing test](tests/test_pack.cf) compares overlapping moves against a
fresh file and checks appending symbol data.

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

The compiler writes one `.text.<name>` section (and `.rela.text.<name>`) per function, and
`Linker.gc(entry)` (called by `link_exe`) keeps a text section only when `_start` reaches it through
relocations; data sections are all kept, and so is what they point at. `cc` gets `-Wl,--gc-sections`
from the driver for the same effect. (`tests/test_gc.cf`)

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
