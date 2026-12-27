# Win64 runtime measurements

The [workflow](../../../../../.github/workflows/perf-windows.yml) builds both
Win64 compilers on Linux from the public Coffee seeds and checks the bootstrap
fixed point. Two independent Windows runners verify the compiler hashes and
build a native runtime for each revision. The candidate runs the Win64 host
tests twice, first with locally built images and then with images cross-compiled
on Linux and verified by hash.

To repeat one round, extract the workflow's matching `win64-drivers`
artifact under `drivers` in an otherwise empty directory. Use the measured
checkout with full Git history, PowerShell 7, x64 MSVC and SDK, Clang and
Python 3.10+. Run from the repository root. Use a fresh directory and
`-Round 2` to reverse the initial order.

```powershell
./coffee/jit/tools/perf/windows/run.ps1 -Root C:\perf-win1 -Baseline 0c67905729fd23e9225357f4a12746243a56f321 -Round 1
```

## Timing boundaries

Each runner alternates ten pairs on one allowed logical CPU. Each side
launches 12 new processes per engine per pair, rotating engine order.
The executable uses `LoadLibrary` for all three engines. Both native DLLs
export `line_total` from [cold.c](../cold.c) or [cold.cf](../cold.cf).
The JIT uses the same Coffee source compiled to a runtime CFL2 image.
All paths check the result for a varying argument, release their resources
and exit before the next sample. Filesystem caches may be warm.

* `exec_to_main` starts immediately before Python launches the child and
  ends at the first counter read in C main. It includes launcher overhead,
  process creation and CRT startup. `exec_to_result` ends at first return.
* `cold_open` covers DLL loading including initialization, `cold_resolve`
  covers export lookup and `jit_cold_prepare` covers reading the image,
  creating the owner, loading CFL2 and releasing the input buffer.
* `first_ffi` measures the first native ABI call or checked JIT call.
  `open_to_result` starts at DLL loading and ends on that return.
  Result validation, teardown and printing occur after the final timestamp.
* `reload_*` measures repeated DLL loading inside one process using the
  mix workload and a pre-read JIT image. After three warmups each engine
  contributes 16 samples per pair and side. Each `hot_call` averages 4,096
  calls. The profile and kernel probes also take 16 samples per pair.

Parent and child read QueryPerformanceCounter. Subtract raw ticks before
converting to nanoseconds. Calls below one tick can yield zero, so percentage
changes are blank for a zero baseline. The reports contain raw timings and
reload process resource counters in `samples.json`, P50, nearest-rank P95
and P99, changes and faster pair counts in `summary.csv`, and separate
heap test results in `*.heap`. Keep runner results separate.
