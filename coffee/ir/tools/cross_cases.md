# Cross-target exit checks under QEMU

On Linux, build the host runner from the repository root. The runner uses
procfs, the Coffee lexer and the process helpers in `driver/tools/diff_process.cf`.
Choose an absolute path to a writable disk directory for temporary files.
Set `W` to the directory containing the host compiler from the seed build.

```sh
W="$PWD/target/coffee-seed"
T="$W/cross"
mkdir -p "$T"
export TMPDIR="$T" TMP="$T" TEMP="$T"
cd coffee
"$W/coffee2" ir/tools/cross_cases.cf -I driver/tools -I driver/src \
    -I ld/src -I ir/src -I lexer/src -j 1 --verify --no-cc -o "$W/cross_cases"
```

## CI integration

The CI cross job runs `coffee/driver/tools/cross-gates.sh "$W" [work-dir]`
from the repository root. Only `coffee2` is required in `$W`. Before the
191-case runs, the script compiles [test_scalar_targets.cf](../../driver/tests/test_scalar_targets.cf)
and [test_wide_literals.cf](../../driver/tests/test_wide_literals.cf)
and runs both in the work directory (default `$W/cross`) with `$W` first on
`PATH`. It requires `qemu-loongarch64`, `qemu-ppc64le` and `qemu-mips64el`
so the test cannot silently fall back to ELF checks when QEMU is missing.
Each scalar target runs three programs at both `-O0` and `-O1` and checks
that unsupported inputs are rejected. The second test covers high-bit literals,
overflow, shifts and loop back edges at both levels on x86-64 and the three
experimental targets.

Run from `coffee/` so the tool can enumerate `compat/tests/*.cf`. Require
the expected count on each call. Let the runner's exit status reach the
CI step directly. Piping through `tail` or `tee` in a POSIX shell can hide a
failure. With `set -e`, the following stops at the first failed check.

```sh
set -e
for t in riscv64-linux riscv64-linux-rva22 riscv64-linux-rva23 aarch64-linux; do
    "$W/cross_cases" "$W/coffee2" --target="$t" --expect=191 -j 1
done
for t in riscv64 aarch64; do
    "$W/coffee2" jit/src/main.cf -I jit/src -I driver/src -I ir/src \
        -I ld/src -I own/src -I types/src -I sema/src -I parser/src \
        -I lexer/src --target="$t-linux" --static -j 1 -o "$T/cfjit.$t"
    "$W/cross_cases" "$W/coffee2" --target="$t-linux" \
        --sandbox="$T/cfjit.$t" --expect=191 -j 1
done
```

The runner covers the QEMU case loops only. Keep the self-compilation
checks separate. The optional interpreter is outside this runner.

## Running selected cases

```text
cross_cases coffee2 [name-filter] [--target=TARGET] [--sandbox=cfjit [--plain]] [--expect=N] [-j 1]
```

The optional substring selects names before compilation. For example,
`"$W/cross_cases" "$W/coffee2" test_concat_two_variables --expect=1`
runs a single case on the default target. The tool runs serially.

| Target | QEMU command |
| --- | --- |
| aarch64-linux (default) | qemu-aarch64 |
| riscv64-linux | qemu-riscv64 |
| riscv64-linux-rva22 | qemu-riscv64 -cpu rva22u64 |
| riscv64-linux-rva23 | qemu-riscv64 -cpu rva23u64 |

Each literal `exits(name, source, status)` contributes one program.
The lexer skips comments and preserves embedded strings as tokens.
The outer source escapes for newlines, tabs, quotes and backslashes are
decoded once. Status is a signed decimal literal compared modulo 256.

Static runs use `--static`. Sandbox runs pass the selected `--target` to
`coffee2 --emit-lib=runtime`. QEMU starts the guest `cfjit` with `--sandbox`
and no target flag. The JIT detects the guest CPU and selects base-register
mode. `--plain` omits the sandbox flag.

On success the runner returns 0 and reports the mode, target and case count.
It returns 1 if no cases match, the count is wrong, the input is malformed
or a compile or run fails. Bad options and startup errors return 2. Each child has a 120-second
deadline. A negative status denotes a signal, -256 a timeout and -257 a
supervisor error. A failing compile or run leaves the source, available
logs and artifact in the printed directory under `TMPDIR`. Successful
runs clean up their files.

If the child cannot set up its environment or execute the tool, it exits
with a sentinel different from the expected byte. In that case the printed
status is from the launcher. Check the log for `cannot execute`.

## Validation

At snapshot `8b28ea9b` the six CI invocations above each passed all 191
cases on QEMU 10.2.1. A selected case also passed with the RVA23 CPU and
RISC-V sandbox together, and in AArch64 plain mode. Separate fixtures
checked negative and wrapped exit values, skipped comments and strings,
a mismatched guest result, a compile error and missing compiler output.
Missing QEMU, absent or wrong-architecture cfjit, unknown targets, empty
selections and mismatched counts all produced nonzero exit statuses.
