<a id="如何找热点和无意义的代码"></a>

# Find hot spots and unnecessary work

[简体中文](find-hot-spots.zh-CN.md)

Follow the [build guide](build-the-compiler.md) to set `PATH` and put
temporary files on the project disk. To collect samples, use Linux on x86-64, AArch64 or RV64 and make sure you can trace a child
process with `ptrace`. To inspect the compiler's
output without running the program, skip to
[Inspect the generated code](#inspect-the-generated-code).

<a id="找热点"></a>

## Find hot spots

Run `tea prof` in a project to profile the entry point in `coffee.toml`.
Tea builds it with `-O1` and `-g` by default, then runs it under `cfprof`.

```bash
tea prof
tea prof app.cf --top 10 --hz 2000 -- arg
tea prof app.cf --jit --seconds 5
```

The second command profiles `app.cf`, requests 2,000 samples per second
and shows up to ten rows per function or line table. Everything after
`--` goes to the program. Replace `arg` with your own input.

Tea links native builds statically. With `--jit`, `cfjit` records the
loaded function addresses in a map under `target/prof/`. The profiler
removes the map after sampling. If an interrupted run leaves a map
behind, the profiler refuses to reuse that path.

To control how the program links, build it yourself and pass the matching
line table to `cfprof`. If the program needs shared libraries, omit
`--static`. Use `--dynamic` to force linking with `cc`.

```bash
coffee2 app.cf -j 1 --static -g -O1 --lines app.lines -o app
cfprof --lines app.lines --seconds 5 -- ./app
```

For a slow or unresponsive program, add `--seconds 5` to either `tea prof`
or `cfprof`. When the time limit expires, the profiler kills the child
and prints a report based on the samples it collected.

1. Start with the function at the top of the first table. Its `self%`
   tells you how often the profiler caught it executing its own code.
2. Look up that function under `called from` to see which callers account
   for the most samples. Check those callers for the relevant call sites.
3. Check the `line` table for the most frequently sampled source lines.
   If you see no samples, try a longer workload.

To make a flame graph, add `--folded out.txt` before `--` and open
`out.txt` in Speedscope or pass it to `flamegraph.pl`.

<a id="检查生成的代码"></a>

## Inspect the generated code

```bash
coffee2 app.cf -j 1 --emit-obj --stats --lint-perf -o "$TMPDIR/app.profile.o"
```

`--stats` lists the 30 largest functions by machine code size and totals
for all functions. A high `spills` count means the compiler placed many
values on the stack. Check the stack frame size (`frame`) and the
function's sample count to see whether register pressure warrants a
closer look.

`--lint-perf` flags potential waste, including allocations and copies
inside loops. Check for side effects before removing an operation, then
run your tests and profile the same workload again.

<a id="剖析编译器自己"></a>

## Profile the compiler

From the repository root, run the profiling script. It builds a copy of
`coffee2` with `-g` and profiles that copy as it compiles itself.

```bash
coffee/driver/tools/profile-compiler.sh
```

<a id="参考"></a>

## References

- [`cfprof` options and report format](../reference/cfprof.md)
- [Compiler options](../reference/cli.md) for `--stats`, `--lint-perf` and `-g`
- [`tea prof`](../reference/tea.md#tea-prof)
