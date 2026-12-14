# Linux ELF clients without cc

Run this Bash block from the repository root with the driver under test in
`$COFFEE2` (an absolute path). Set `GUEST_USR` to the absolute `usr` directory
of the unpacked Ubuntu libc6-arm64-cross and libc6-riscv64-cross packages.
The runner needs QEMU user mode and GNU readelf. Use a fresh on-disk
`TMPDIR` for each job.

```bash
COFFEE2="$PWD/target/bin/coffee2" GUEST_USR=/usr TMPDIR="$PWD/target/elf-check" \
    coffee/driver/tools/check-dynamic-elf.sh
```

The client checks argc, argv, the environment, libc output flushed at exit,
libm, state across two calls into a Coffee DSO, and its floating-point ABI.
Only the directory with the resolved `.cfc` enters RUNPATH. The extra
`-I` directory supplies the target libc and libm at link time.

The host helper builds a second executable from a small object made with
the linker test kit. It rejects a mismatched ELF machine before linking
against the real libc. A COPY relocation and glibc's aliases must share
the initialized `environ` pointer. The AArch64 case also reads local data
through a separate GOT slot. Neither case needs a cross C compiler.
