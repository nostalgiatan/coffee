# Native compiler differential tests

Run these commands from the repository root on Linux with procfs mounted.
The harness, program generator and reference interpreter are all Coffee.
The harness uses the system libc for process and file operations. The
`--no-cc` option selects Coffee's built-in linker for the harness.

```sh
export PATH="$PWD/target/coffee-seed:$PATH"
mkdir -p target/coffee-seed/diff
export TMPDIR="$PWD/target/coffee-seed/diff"
coffee2 coffee/driver/tools/differential.cf -j 1 --no-cc -o "$TMPDIR/differential"
"$TMPDIR/differential" coffee2 --seed 20261212 --cases 32 --diagnostics
```

After a CI bootstrap, substitute `"$RUNNER_TEMP/w/coffee2"` for
`coffee2` in both commands. The positional argument selects the
compiler under test by path or by name on `PATH`. A previously built harness
can also test a different compiler. The two adjacent modules
[`diff_cases.cf`](diff_cases.cf) and [`diff_process.cf`](diff_process.cf)
are needed only when building [`differential.cf`](differential.cf).

## Options

| Option | Meaning | Default |
| --- | --- | --- |
| `--seed N` | Signed decimal integer | 1 |
| `--cases N` | Generate indices 0 through N−1, 1 ≤ N ≤ 10000 | 32 |
| `--case I` | Select one index, 0 ≤ I ≤ 9999, mutually exclusive with `--cases` | unset |
| `--timeout S` | Seconds per compilation or execution, 0 < S ≤ 120, fractions allowed | 10 |
| `--diagnostics` | Also check four rejected programs in both modes | off |

The harness runs serially and passes `-j 1` to each compilation. Exit codes
are 0 for success, 1 for a failed check and 2 for usage or startup errors.
A successful run of the example prints

```text
PASS seed=20261212 cases=32 native_runs=64 modes=default,-O0 diagnostics=8
```

## Coverage and reference calculation

Each index has its own Park–Miller stream keyed by the normalized decimal
seed and index. Selecting one case produces the same input as selecting it
in a batch. The stream changed in the Coffee migration. Historical seeds
from the Python tool do not identify the same sources. Keep the original
`case.cf` when investigating an older failure.

Even indices generate a `for` loop and odd indices a `while` loop. Each
program calls the same function four times with zero, one, a full branch
period, and 7–12 iterations. A full period visits both arms. Each arm
evaluates a randomly grouped expression over the previous value, loop
counter, starting value and a small constant using `+`, `-` and `*`.
In each group of four programs, the first two update the sum directly.
The other two pass the accumulator to a `mut` parameter, return the sum
with `take` and transfer the formatted string with `take` before writing it.

The renderer recursively emits parenthesized source. The interpreter
evaluates nodes in construction order, cycles a branch cursor and computes
signed remainder by dividing the magnitude and restoring the sign. It
calculates expected output before either compilation. The running value
stays within ±1008 after reduction. All intermediate values fit in signed
64-bit arithmetic. Each executable must independently exit zero, emit
exactly the four decimal sums and a newline, and leave stderr empty.
Both modes, default optimization and `-O0`, must pass. A compiler defect
shared by the harness and generated code could still go undetected.

With `--diagnostics`, every rejection must exit with code 1, report the
expected whitespace-delimited code within the first 1024 bytes of stdout
or stderr, and leave no output executable.

| Code | Rejected program |
| --- | --- |
| E200 | Uses an undefined name |
| E300 | Reads a value after `take` |
| E400 | Returns a mutable reference to a by-value parameter |
| E401 | Passes two aliases of the same mutable reference to one call |

## Failure evidence and replay

Each case has a private directory under `$PWD/target/coffee-seed/diff/`.
Child processes use it as their working directory and `TMPDIR`, read stdin
from `/dev/null`, have a 16 MiB per-file limit and cannot dump core. A
monotonic deadline applies separately to every stage. On timeout the
harness kills the process group and reaps its direct child.

Successful cases are removed. The first failure stops the batch and prints
the seed, label, stage, artifact directory and replay command to stderr.
The directory retains `failure.txt`, `case.cf`, `expected.out` for valid
programs, per-stage stdout and stderr (for example `O0-run.out` and
`O0-run.err`), and any binaries produced. An exit reported as a negative
signal number indicates a terminated child. Status −257 indicates a
supervisor error. A diagnostic replay runs case 0 and the diagnostic suite.

For example, to replay a single program with the same tool revision and
compiler, run

```sh
"$TMPDIR/differential" coffee2 --seed 20261212 --case 9
```

For seed 20261212, case 9 has expected output `-10 -2 28 -846` plus a
newline. A very small timeout such as `--timeout 1e-6` can exercise failure
capture. Scheduling affects timeout reproduction.

## Local validation

On Linux x86-64 both the previous and freshly bootstrapped compilers passed the 32-program
example above. Targeted checks also covered single-index replay, invalid
arguments, a compiler error, timeout artifacts and process-group termination.
The Linux syscall selection includes AArch64 and riscv64. These hosts were
not exercised in this validation.
