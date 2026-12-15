# Writable globals in Coffee Mach-O images

Run [test_mach_data.cf](test_mach_data.cf) from a clean scratch directory.
The following commands start in the source root with `coffee2` on `PATH`
and `TMPDIR` set to a writable directory on disk.

```bash
mkdir -p "$TMPDIR/mach-data"
coffee2 coffee/ld/tests/test_mach_data.cf -O0 --verify -j 1 \
    -I coffee/ld/src -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src \
    -o "$TMPDIR/mach-data/test_mach_data"
(cd "$TMPDIR/mach-data" && ./test_mach_data)
```

The test invokes `coffee2 --emit-obj` for each macOS target and links the
objects through the local Coffee linker sources. No SDK or external linker
is required. Expect one PASS per target. The diagnostic about a missing
entry in `__text` comes from a negative test with a data symbol named
`_main`.

- `*-globals.o` combines two objects. The first has a private global and
  no constant pool. The second has a global, a string and a call into the
  first. The test also links them in reverse order and checks a second
  partial link for byte stability.
- `*-globals.exe` has separate RX, RW and read-only segments. The test
  checks symbol addresses, patched instructions, initialized data, padding
  and SHA-256 slots covering the data pages. The initial counter is 3.
  Calling the entry twice in one mapping should return 42 and 43. A fresh
  mapping should return 42.
- `*-rate.exe` initializes a floating-point global and should return 42.
  The x86-64 object carries inline float constants in its text section.
- In-memory fixtures cover function addresses, an interior pointer 4104
  bytes into a global, and rejection of invalid section records, duplicate
  offsets, cross-symbol addends, mismatched ARM64 pairs, unresolved addresses in strict object reads
  and branches into data.

The input contract is the Coffee object writer's section order and symbol
layout. Address loads can refer to local or sibling definitions or the
literal pool. Direct calls may resolve across inputs. The final link needs
a text entry. Remaining calls and closed-unit function addresses may target [supported libSystem functions](mach-imports.md).
The data payload contains file bytes and has no pointer fixups. The test
checks file structure on the build host. Startup through dyld and system
signature verification require a separate macOS run.
