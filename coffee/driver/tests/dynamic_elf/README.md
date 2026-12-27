# Linux ELF clients without cc

From the repository root, set `$COFFEE2` to the absolute path of the driver
under test. Set `GUEST_USR` to the absolute path of the `usr` directory from
the unpacked Ubuntu libc6-arm64-cross and libc6-riscv64-cross packages.
Run the Bash commands with QEMU user mode, GNU readelf and a fresh on-disk
`TMPDIR` for each job.

```bash
COFFEE2="$PWD/target/bin/coffee2" GUEST_USR=/usr TMPDIR="$PWD/target/elf-check" \
    coffee/driver/tools/check-dynamic-elf.sh
```

The client checks argc, argv, the environment, libc output flushed at exit,
libm, state across two calls into a Coffee DSO, and its floating-point ABI.
Only the directory with the resolved `.cfc` enters RUNPATH. The extra
`-I` directory supplies the target libc and libm at link time.

The runner compiles a temporary copy of `cf_owned.cf` once, removes that
copy, then uses the same portable `.cflib` to generate the `.cfc` and both
guest DSOs. It checks that `-c` preserves all three `take` parameters.
The DSO built directly from `provider.cf` joins pairs of strings. The
portable library's `longer` returns the first string in one call and the
second in another. The client checks both strings before passing each to
`count`. Exit codes 4 and 5 identify the failing case.

For each guest, the runner checks for one dynamic relocation per imported
function under test, including `free` in the portable library's DSO and
`malloc`, `memcpy` and `free` in the source-built DSO.

The host helper builds a second executable from a small object made with
the linker test kit. It rejects a mismatched ELF machine before linking
against the real libc. A COPY relocation and glibc's aliases must share
the initialized `environ` pointer. The AArch64 case also reads local data
through a separate GOT slot. Neither case needs a cross C compiler.
