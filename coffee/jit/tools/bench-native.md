# Native cfjit baseline

Build native `coffee2` and `cfjit` binaries first, then run the benchmark from the repository root.

```bash
coffee/jit/tools/bench-native.sh
```

The optional first argument selects the directory containing both tools. It
defaults to `$B` if set, then `target/coffee-seed`. Use Linux x86-64 or AArch64
with Bash 5+, GNU time at `/usr/bin/time` and readable `/proc/self/exe`. Choose
a trusted, executable directory on disk for `TMPDIR` (default `target/`).
The script removes its private directory on exit.

The script compiles [one Coffee source](bench_native.cf) with
`-j 1 -O1 --verify` into a runtime `.cflib` (`--emit-lib=runtime`) and a
static executable. Each round uses a fresh module path and a new process
per row. All three JIT invocations use identical module bytes and
`--cache --time` with default verification.

| Case | Work and required evidence |
| --- | --- |
| `cold` | 10,000 steps. Empty image cache, including generation and cache write. Requires both `read_cflib` and `generate`. |
| `hit` | Same short run. Requires only the final JIT timing before the result. |
| `compute` | Same hit check, 10,000,000 dependent integer steps. |
| `aot` | Same long run in the static executable for comparison. |

Use the TSV only after exit 0. Compare medians of rounds 1 to 5 on the same
machine. For startup, `wall_us` spans the Bash command including process
launch, JIT diagnostics, execution and exit (`EPOCHREALTIME`). The OS page
cache stays intact. For native throughput, compare `loop_ns` for `compute`
and `aot`. The workload reads `CLOCK_MONOTONIC` around just the loop.
The separate `rss` round measures peak resident KiB for each whole process
with GNU time (`%M`), keeping that wrapper out of the wall samples.
A dash means unmeasured. There are no speed or memory thresholds.

Every process must exit successfully and print the expected step count and
final Park–Miller state. Starting at 1, each step multiplies by 16807 modulo
2147483647. Independently reproduce both expected states by repeated squaring
in 64-bit Bash arithmetic.

```bash
for n in 10000 10000000; do
    v=1 a=16807
    for ((k=n; k>0; k>>=1)); do
        if ((k & 1)); then v=$((v * a % 2147483647)); fi
        a=$((a * a % 2147483647))
    done
    echo "$n $v"
done
# 10000 1043618065
# 10000000 1768507984
```
