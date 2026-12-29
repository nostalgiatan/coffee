<a id="cfprof"></a>

# cfprof

[简体中文](cfprof.zh-CN.md)

[`cfprof`](../../coffee/prof/src/main.cf) starts a program on Linux (x86-64, AArch64 or RV64)
and pauses it periodically to sample its call stack. At each stop, it
reads the registers and follows the frame pointer chain from `rbp`, `x29` or `s0`.
You need procfs and permission to trace the child with `ptrace`.
Sampling works without `perf` or Valgrind.

See the [profiling guide](../how-to/find-hot-spots.md) for a walkthrough.
The [module README](../../coffee/prof/README.md) covers local builds,
unit tests that run without tracing and a native profiling example.

```text
cfprof [--hz N] [--top N] [--seconds N] [--lines file] [--folded file] [--syms elf] [--jit-map file] [--] program [args...]
```

<a id="参数与退出码"></a>

## Options and exit status

| Option | Meaning | Default |
| --- | --- | --- |
| `--hz N` | Request 1 to 1,000,000,000 samples per second. The minimum sleep interval is one nanosecond. | 997 |
| `--top N` | Show up to N rows in each function and source line table. Valid values range from 1 to 10,000. | 25 |
| `--seconds N` | Limit the run to 1 to 9,223,372,036 seconds. The upper bound keeps the duration in nanoseconds within a signed 64-bit integer. | No limit |
| `--lines file` | Read the source line table from the same build as the program. | No line table |
| `--folded file` | Write one folded stack per sample in collection order, outermost frame first. | No folded output |
| `--syms elf` | Read function symbols from the specified ELF file. | Program executable |
| `--jit-map file` | Reserve a new file for `cfjit` to record function addresses. An existing path causes an error. | No JIT map |

Pass each option and its value as separate arguments. If you repeat an
option, `cfprof` checks every occurrence and uses the last value.

- Use only ASCII decimal digits for numbers. Leading zeros are allowed.
  Zero, signs, whitespace, fractions and out-of-range values are invalid.
- File arguments must be nonempty. If a filename starts with a dash,
  write it as `./-name`.
- Use `--` to end option parsing before a program name that starts with a
  dash. Once `cfprof` reaches the program name, it passes all remaining
  arguments to the program unchanged.

For a native build, generate the line table with
`coffee2 prog.cf -j 1 -g --lines prog.lines -o prog`. For a JIT build,
run `cfjit prog.cflib --lines --no-run` to write `prog.cflib.lines`.

Folded stacks use the format `a;b;c 1`, where `a` is the outermost frame
and `c` is the function executing at the time of the sample. You can read
the file with `flamegraph.pl` or Speedscope. `--top` limits only the
text report.

On normal completion, `cfprof` returns the program's exit status.

- Exit code 2 indicates an unknown option, a missing value, an invalid
  number or a missing program name. For these errors, `cfprof` prints
  a diagnostic and usage to standard error before starting the program.
  Failure to reserve a JIT map or start the child also returns 2.
- Exit code 124 indicates a timeout. `cfprof` kills the child and prints
  the report. It checks the time between samples, so the run can take
  slightly longer than requested.

<a id="报告"></a>

## Report

The first line gives the sample count, requested frequency and elapsed
time in milliseconds. With zero samples, the report contains only this
summary and a suggestion to run longer or raise `--hz`. The folded stack
file, if requested, is empty.

All percentages use the total sample count as the denominator. `cfprof`
truncates them to one decimal place.

| Column or table | What counts |
| --- | --- |
| `self%` | Each sample counts once for the innermost function. The first table's `samples` column gives this count. |
| `incl%` | Each sample counts once for every distinct function on the stack, even in recursive calls. The second table ranks functions by this count. |
| `called from` | `cfprof` takes up to six functions from the top of the `self%` table. For each one, it skips consecutive frames of that function and counts the first different symbol as the caller. It lists up to three callers per function, with sample counts and percentages in parentheses. |
| `line` | Each sample counts toward the source line of the innermost address, if known. Addresses with no matching symbol appear as `[unknown]` in the function tables and have no source line. |

Rows sort by decreasing sample count. Ties sort by function name or full
source line label in ascending byte order. Symbols with identical names
keep their symbol table order. For equal counts, `[unknown]` comes last.

<a id="限制"></a>

## Limitations

- **Sampling scope.** `cfprof` samples only the main thread of the initial
  child. Scheduling and the cost of stopping the thread usually lower
  the actual sampling rate. A program that runs for only a few milliseconds
  may finish before the first sample.
- **Memory and report time.** Samples stay in memory until `cfprof`
  generates the report. Each pass that counts samples or writes folded
  stacks uses a 16 KiB cache of recently resolved addresses. Repeated
  stacks need fewer symbol lookups. With little repetition, the cache can
  slow down reporting. See the [benchmark results](../architecture/validation.md).
- **Native symbols.** Compile with `-g` to keep function names in the ELF
  symbol table. For a position-independent executable, `cfprof` reads
  the load address from `/proc/PID/maps`. With `--dynamic`, the compiler
  links through `cc`. Whether the executable is position-independent
  depends on the system toolchain.
- **Stack unwinding.** `cfprof` handles function prologues separately.
  A library function that omits the frame pointer can cut the stack
  short. A sample between `pop rbp` and `ret` can miss the immediate caller.
- **JIT maps.** `tea prof --jit` manages a fresh map under `target/prof/`.
  When running the tools directly, give them the same unused path.

  ```bash
  cfprof --jit-map run.map -- cfjit app.cflib --jit-map=run.map
  ```

  After sampling, `cfprof` removes the path and reads the map through the
  original file descriptor. It warns if the map is empty or incomplete.
  An interrupted run can leave the file behind. The separate
  `cfjit --perf-map` option uses a fixed system path for Linux perf.
