# Compare three linkers for the Win64 serial JIT

The Windows performance job runs this experiment **after** the ordinary full
runtime comparison. Run `run.ps1` with the two compilers and verified fixtures
from the bootstrap job. It needs the x64 MSVC developer shell, Clang, Python
and x86_64-w64-mingw32 GCC. Only the test host needs a C compiler for the
Coffee-only path. The other paths link Coffee-generated code with LINK or
MinGW. The build scripts select the same Coffee entry, export definition and
source order for all three.

- `previous` and `candidate` are full DLLs used through cfjit_new, not managed
  owners. They are release and branch controls. Compare them to each other.
- `coffee`, `msvc` and `mingw` are trusted single-coordinator libraries with the
  same supported API. Compare them to each other. Eager loading and absence
  of worker threads make them unsuitable replacements for the full ABI.
- CRT selection, PE layout, default libraries and startup routines can differ.
  A runtime difference cannot be attributed solely to a linker optimization.

For each width the old compiler emits one verified image shared by all five
paths. A forward and a reverse rotation put each path in each position twice.
The second runner starts in reverse order. Each fresh host loads one DLL,
resolves six entry points and runs 51 independent contexts. Each context
loads the image, calls a varying symbol once, binds it, validates 1,024
calls with changing input, closes, then checks that the binding fails.
Timed entry points use QueryPerformanceCounter. Values below one timer
tick are unresolved. The hot measurement is an average including argument
updates and result validation.

`linkers.csv` retains all measurements in ns. Sample -1 records one DLL
load, symbol resolution and unload per process. Sample 0 records the first
context. Only samples 1–50 enter `linkers-summary.csv`, giving 500 contexts
per width and path per runner. The median uses the midpoint of the central
pair and the upper percentiles use nearest rank. The ready interval includes
creation, load and first call. Compare it alongside the separate phases.
`linkers.json` records file sizes and hashes, plus a single end-to-end build
duration per serial path including staging and Python launch, before smoke
tests. Do not infer build-time percentiles from these two runs.

## Separate runtime selection from the linker

The default serial build uses the system Universal CRT for heap operations.
After the main rotation, build the same Coffee DLL again with `--crt msvcrt`
and `--crt ucrtbase`. Check the import tables for allocation and copying
and reuse the original image after verifying its digest. The extra rotation
uses six fresh processes per runtime and width, each with 50 measured
cycles. See `crt.json`, `crt.csv` and `crt-summary.csv`. Labels in these
files identify the runtime used by Coffee's linker. The `msvc` label in
`linkers.csv` identifies Microsoft's linker and its normal startup code.

## Locating a slow close

After the regular runs, [trace_serial.py](trace_serial.py) rebuilds the
three DLLs and the two runtime controls with `--trace`. Each runs in its own process with the same
512-function image. After eight warmups the host collects 200 new contexts.
It checks each first call and closes the context before reading timestamps.
Each DLL produces a `.cftrace` file and a JSON report named for its linker.

Compare prepare, release_images, exports, modules and remaining within
each instrumented run. These boundaries follow automatic destruction,
including clock and marker costs. They cover the JIT's internal work.
The primary probe times host calls. Inspect one complete record to see
which phase contributed to a slow call. Adding individual phase P99 values
does not give the P99 of the whole operation.

[phase_report.py](../phase_report.py) also converts the original lifecycle
samples from `churn.jsonl` on Linux, macOS and Windows. The offline Coffee
reader checks 3,600 cycles per job. A separate calculation verifies counts,
inclusive time, self time and nearest-rank percentiles. With even sample
counts this P50 can differ from an interpolated median. The compiler trace
measures the reader build. For macOS this runs on the Linux cross-build host.

## Locating a slow managed load

After the timing comparisons, the Windows job builds a separate threaded
DLL with [`-TraceLoad`](../../../windows/trace.md#managed-loads). The
[probe](../load_trace.py) writes `indexed-load.cftrace` and
`indexed-load.json` for 1,200 fresh owners. Compare the individual
children of slow `jit.load` records in the raw trace. This sample
includes extra clock reads and uses a single coordinator. Use `churn.jsonl`
for the uninstrumented comparison against the previous release.

The [interleaved control](../interleaved.py) loads both production DLLs
in a separate process and verifies that their function addresses differ.
It uses the same `linkers-512` input for both sides. It warms up 512 pairs
and records 10,000 pairs with alternating order in `interleaved.csv` and
`interleaved.json`. Compare wall-clock values. Windows thread CPU time
often has insufficient resolution for individual load or call samples.
