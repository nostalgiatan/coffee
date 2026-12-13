# Native compiler differential tests

Python supplies an independent reference for the generated Coffee programs.
Only this test step needs the reference implementation. Bootstrapping the
compiler and running the generated executables do not require Python.

Run this from the repository root after the CI bootstrap step on Linux with
Python 3.8+ and a native compiler.

```sh
python3 coffee/driver/tools/differential.py "$RUNNER_TEMP/w/coffee2" --seed 20261212 --cases 32 --diagnostics
```

For a local x86-64 smoke test with the committed seed, use the following commands.

```sh
export TMPDIR="$PWD/target/diff"
mkdir -p "$TMPDIR"
gzip -dc coffee/driver/seed/coffee2-x86_64.gz > "$TMPDIR/coffee2"
chmod +x "$TMPDIR/coffee2"
python3 coffee/driver/tools/differential.py "$TMPDIR/coffee2" --seed 20261212 --cases 4 --diagnostics
```

The seed checks the harness. Use the freshly built compiler to test source changes.

## Coverage and limits

Each index has its own Python random stream keyed by seed and index. Even
indices generate a `for` loop and odd indices a `while` loop. Each program
calls the same function four times with zero, one, a full branch period, and
7–12 iterations. A full period visits both arms. Each arm evaluates a randomly
grouped expression over the previous value, loop counter, starting value and
a small constant using `+`, `-` and `*`. In each group of four programs,
the first two update the sum directly. The other two pass the accumulator
to a `mut` parameter, return the sum with `take` and transfer ownership of
the formatted string with `take` before writing it.

Python evaluates the expression trees separately from Coffee source rendering.
It models signed remainder using the sign of the dividend. The running value
stays within ±1008 after reduction, and the four operands and weighted sums
fit in signed 64-bit arithmetic. Each compiled executable must exit zero,
produce exactly the four expected decimal sums on stdout and leave stderr
empty. Both default optimization and `-O0` must pass independently. Optional
`--diagnostics` checks four rejections in each mode. Every rejection must
exit with code 1, report the expected diagnostic and leave no executable.

| Code | Rejected program |
| --- | --- |
| E200 | Uses an undefined name |
| E300 | Reads a value after `take` |
| E400 | Returns a mutable reference to a by-value parameter |
| E401 | Passes two aliases of the same mutable reference to one call |

The tool runs serially. Defaults are `--seed 1 --cases 32 --timeout 10`.
Select 1–10000 programs or one zero-based `--case` in 0–9999. The timeout
applies separately to each compilation and execution, in seconds above zero
and at most 120. On timeout the tool kills the process group. Child processes
have a 16 MiB per-file limit and cannot dump core.

## Reproduction

A failure stops the batch and prints the stage, artifact directory and replay
command. Use the same Python version, tool revision and compiler for replay.
For example, to run just index 9 from the CI batch, run

```sh
python3 coffee/driver/tools/differential.py "$RUNNER_TEMP/w/coffee2" --seed 20261212 --case 9
```

Each case uses a fresh working directory under the repository's `target/diff/`
and sets child `TMPDIR` to that directory. Successful cases are removed.
Failures retain `case.cf`, the expected output for valid programs, per-stage
stdout and stderr, and any binaries produced. Exit codes are 0 for success,
1 for a failed check and 2 for invalid arguments, including zero cases.
