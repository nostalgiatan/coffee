<a id="cfprof"></a>

# cfprof

[简体中文](cfprof.zh-CN.md)

On [Windows](../../coffee/platform/windows/builtin/cfprof.cf) and
[macOS](../../coffee/platform/macos/sdk/cfprof.c), run `cfprof -- program [args...]`
to measure elapsed time, user and kernel CPU time and peak memory for one
process. In this checkout both SDKs also read completed traces with
`--trace`. The published 0.13.1 packages on these hosts report process
totals only.

[`cfprof`](../../coffee/prof/src/main.cf) starts a program on Linux (x86-64, AArch64 or RV64)
and pauses it periodically to sample its call stack. At each stop, it
reads the registers and follows the frame pointer chain from `rbp`, `x29` or `s0`.
You need procfs and permission to trace the child with `ptrace`.
Sampling works without `perf` or Valgrind.

See the [profiling guide](../how-to/find-hot-spots.md) for a walkthrough.
The [module README](../../coffee/prof/README.md) covers local builds,
unit tests that run without tracing and a native profiling example.

## Managed JIT counters

In builds from this checkout, run `cfprof --trace work.cftrace --jit-json`
on a runtime comparison artifact. Each snapshot contains cumulative
[owner metrics and progress](../../coffee/prof/README.md#jit-compilation-counters)
at load, bind, call and replacement. A new generation resets the counters.
Compare decoded and compiled counts before interpreting elapsed time.

## Phase timing

Use the 0.13.1 compiler and trace reader. The v0.13.0 release
predates `--time=trace`. Capture the output from one compiler at a time.
Run JSON diagnostics separately because `--diagnostics=json` conflicts
with `--time=trace`. The Linux profiler reads
completed logs without launching or tracing a program. On Windows and
macOS with a 0.13.1 release package, build the [standalone reader](../../coffee/prof/README.md#analyze-compiler-phases-offline)
and substitute `cfprof-trace` for `cfprof` below.

```sh
coffee2 app.cf --time=trace -o app > build.log
cfprof --trace build.log
cfprof --trace build.log --json > phases.json
cfprof --trace build.log --events > events.jsonl
cfprof --trace build.log --folded > stages.folded
```

With a reader built from this checkout, `--self-json` reports nearest-rank P50, P95 and P99 of each occurrence’s exclusive time. The extra `percentile_basis` field is `self_ns`. The existing `--json` uses inclusive time.

Choose one format. `--events` writes one JSON object per occurrence in completion order. Its zero-based `id` and forward `parent` reference (-1 for a root) distinguish repeated calls. The other fields are `name`, `self_ns` and `inclusive_ns`. CFTRACE v1 carries no timestamps or thread IDs.

`--folded` writes semicolon-separated paths weighted by exclusive nanoseconds to stdout. Zero weights are omitted. These weights sum to the total root time. Live sampling uses `--folded FILE` and counts samples.

Each `CFTRACE` line contains five tab-separated fields. The marker comes
first, followed by version `1`, depth, inclusive nanoseconds and a phase
name matching `[A-Za-z0-9._-]+`. The two numbers are unsigned decimal
text limited to signed 64-bit range. Children precede their parent.
Depth zero starts a separate timing total. Concatenate complete logs
to compare repeated runs. Keep concurrent writers in separate files.

The table groups calls by full path. For example, two `object/optimize`
calls lasting 5 and 8 ns have count 2 and inclusive time 13 ns. Self time
subtracts direct children once. P50, P95 and P99 use the nearest rank
of individual inclusive durations, so the example has P50 of 5 ns and
P99 of 8 ns. The JSON flag here writes to stdout. Schema 1 reports
`roots` (the number of depth-zero records) and `rows` with `path`, `count`,
`self_ns`, `inclusive_ns`, `p50_ns`, `p95_ns` and `p99_ns`.

The reader ignores other log lines and accepts LF or CRLF. It returns
status 2 for missing records, malformed or unterminated records, missing
parents, overflow or a child sum larger than its parent's duration.
It cannot detect a missing whole tree. Check the compiler's exit status
before treating a log as a successful build.

## Live sampling

```text
cfprof [--hz N] [--top N] [--seconds N] [--lines file] [--folded file] [--json file] [--syms elf] [--jit-map file] [--] program [args...]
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
| `--json file` | Save the sampling report to a new file. Choose a fresh path for each run. | No JSON output |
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
