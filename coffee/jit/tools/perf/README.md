# Public runtime comparisons

The [Windows](windows/README.md) and [macOS](macos/README.md) suites run on
native hosts. Compare each pair on the same host. All platforms run the
same kernels in C and Coffee and measure load, first call and close for
portable and runtime CFL2 images built from `cold.cf` at `-O1`. The two sets
of metrics use the prefixes `profile_portable_` and `profile_runtime_`.

## Check native Actions archives

Download the ten native ZIPs into one directory, preserving the Actions
artifact names. Check each SHA-256 against GitHub before running the audit.
Keep build artifacts and earlier candidates in separate directories.

```sh
python3 -B coffee/jit/tools/perf/audit_native.py archives new-report "$(git rev-parse HEAD)"
```

The default baseline is the pinned 0.13.1 commit. The audit checks both
revisions, round order, image identities and sample counts. It reads the
ZIPs in place and requires a new output directory. Use `--partial` while
jobs are pending. Missing rounds appear in `coverage.json`. A partial
report cannot establish five-platform acceptance.

Compare P50, P95 and P99 within each run. A bound call sample is the mean
of 4096 calls. Churn samples are individual lifecycle timings. Negative
percentages mean less time. Source measurements have no baseline.

## In-process source compilation

`source-owners.json` covers 1, 32 and 512 functions with one or four
independent managed contexts at a time. Each configuration has 128 samples
after two warmups per lane. The three monotonic nanosecond timestamps in
each row mark entry to source loading, return from loading and return from
the first checked call. The interval includes Python dispatch and contention.
Process CPU also includes warmup, context management and thread startup.
This is a candidate-only diagnostic. The packaged 0.13.1 libraries have no
source entry, so these rows cannot measure a speedup over that release.

The sibling `source-owners.csv` reports nanoseconds. `request` measures
one load through its first checked result. `batch_per_owner` divides the
span from the earliest start to the last result in a synchronized group
by its owner count. It measures amortized wall time, not individual latency.
For four owners there are 32 such groups and 128 request samples. The
P99 of 32 groups is the observed maximum. Run
`python3 -B coffee/jit/tools/perf/test_source_owners.py` to check the
aggregation without a native library.

After unpacking the ten performance artifacts into separate directories
named after the artifacts, use `python3 -B coffee/jit/tools/perf/report.py
ROOT OUT BASE_SHA CANDIDATE_SHA --source`. The command checks both revision
IDs and the paired demand order for each job, then writes the candidate
summary to `OUT/source-owners-ns.csv`. It fails if a host or round is absent.

Open `source-owners.cftrace` with `cfprof --trace source-owners.cftrace --json`.
The harness verifies the 768 request roots, load and first-call totals,
exclusive times and nearest-rank percentiles in `source-owners.phases.json`.
Each request is an independent root. Concurrent requests overlap, so
summing roots does not give elapsed wall time. For even sample counts the
CSV median averages both central values while cfprof reports the lower one.

## Prepared module control

Each job writes `reuse-128.json` and `reuse-512.json`. This control uses
the candidate binary on both sides. Six alternating pairs compare byte
loading with reusing an explicit prepared handle for 100 measured owners
after one warmup. Report preparation and release separately. Include both
one-time costs when estimating the number of instances needed to break even.
The byte digest must match the independent fresh-process A/B in `churn.jsonl`.
The reuse probe also checks lifetime and concurrency on a 512-function image.
The offline trace reader verifies exclusive percentiles in `lifecycle-self.json`.

## Release comparisons

Every performance branch compares against v0.13.1 (c817d1f). Each of
five native targets runs two independent jobs in opposite order. Preserve
artifact directory names. Keep rounds separate when reporting percentiles.
The original dev1 and dev2 data remain readable with their own revisions.

The product probe in `scope.c` times 4,096 two-argument integer products
per sample. `*-groups.csv` reports the median, P95 and P99 over 100 per-row
averages for group widths 1, 8, 64, 512 and 4,096. Each group acquires a
scope once for scalar or batch calls. The indirect C reference uses a
volatile function pointer to prevent inlining. The checked bound method
reserves the generation on each call. All paths validate their results.
This fixture cannot use the one-argument affine shortcut.

Linux AArch64 has a separate native [driver](arm64.sh) for compiler
bootstrap, checked FFI, cold and repeated calls, short cycles, resource
sampling and fresh-process pairs. Each `runtime-arm64-ROUND` artifact includes
the exact revisions and digests and [validated paired timings](arm-report.py)
in `paired.csv`. The extended Linux x86-64 Clang and Rust host comparisons
are specific to the x86-64 suite.

## Entry counts and scoped FFI

Each Linux x86-64, Windows or Mac job writes `{previous,candidate}-sparse.csv` for 22 fresh-owner
cases from 10 to 100,000 exports. Each cell times one traversal, starting at
the last export, with no speculative budget. The 1,000 and 10,000 export
cases also cover 25% and 50% of entries. Both v0.13.1 and the candidate check decoded
bodies, generated functions, demand completions, CPU time and live RX bytes
(including padding) separately from total mapped bytes. An unavailable
background CPU clock reports -1.
The demand benchmark separately grants enough budget to finish all units.

The `cycles` section of each `{previous,candidate}-demand.json` measures
100 fresh owners per shape after one warmup. Sizes are 1, 7, 32, 128 and
512 exports. A second seven-export module calls a registered host function.
The shared library and image bytes are ready before timing starts.
`open` creates the owner, `register` installs the optional host callback,
`load` loads the image, `first` calls one entry and `close` immediately
destroys the owner. `open_to_first` and `cycle` measure elapsed time from
owner creation to first return and to close respectively. All timings include
ctypes dispatch and the callback case includes a Python trampoline.
The report merger emits these as `cycle-1` through `cycle-512` and
`cycle-callback-7` in `timings-ns.csv`.

The `packing` section and merged `packing.csv` cover eight cold traversals
of 512 independent exports on one owner. Each load starts a fresh generation.
One thread and eight threads take turns requesting entries in forward,
reverse, strided and forward order. The threaded case uses a FIFO of names,
so the runtime may see adjacent requests together. No prefetch budget is set.
Every result is checked again with a different input after the traversal.
The probe checks exact demand counts, page-aligned RX capacity, mapped
bytes and stale handles after unloading. Timing includes Python scheduling
and ctypes calls. Keep individual trials separate. A given schedule may
leave every entry on its own page.

The history probes grant four roots after two complete repetitions
of a signed step pattern. The original constant steps go into
`history.csv`. See `periodic.csv` for (+1,+7), (+11,−4,+2) and
(−9,+2,−6,+1). The timer starts after all four speculative units
finish. Each row reports hits and elapsed time for the next four
calls. Use `open_to_first` to measure actual startup.

On all five native targets, `churn.csv` records first-call, close and cycle P95 and P99
for each fresh process. Each side runs six times per width, alternating
order. Compare these with the main probe, where allocator history
includes smaller modules. `churn.jsonl` retains the raw cycles from each
pair. For 512 functions a second 100-sample batch follows the timed
batch, giving 1,200 observations per side per round. Only the first
batch contributes to the historical CSV and CPU/fault counters. Fault counts are unavailable on Windows (NA).

`callable.csv` records six fresh-process pairs per round. Both sides
compile the same C caller against the current header. Its callable values
use the existing scalar ABI, so the baseline also runs the new syntax.
Each process records 100 samples of 4096 checked results for each path.
Five paths rotate order. They cover a C function pointer, vector call,
binary callable, prebound call and a fixed-signature call. For the last
path, both builds use
the exported `cfjit_direct_i64_2`. Compare candidate direct with candidate
callable to isolate the effect of bypassing the argument array. Scope setup is outside the timer. Wall and thread CPU
times are for the whole sample. CPU is -1 on Windows. Divide by 4096 to
obtain a sample mean, not the latency of an individual call.

Linux and macOS also collect a separate 100-cycle `trace` array per
512-function process in `churn.jsonl`. The `*_cpu` fields measure the caller
thread between adjacent wall-clock boundaries. These samples include
timer overhead. Keep them separate from the original two batches. A gap
between elapsed and CPU time alone cannot identify the cause of a stall.

On Linux, Windows and macOS, the separate diagnostic library records
`indexed-load.cftrace` and `indexed-load-close.cftrace` after A/B timing.
Each file has 1,200 roots. The host closes the same owner it just loaded.
Closing a different owner does not finish that sample. Replay either file
with `cfprof --trace FILE --json`. The close intervals cover seven steps.

* `wait` measures entry through registry lock acquisition, including scheduling.
* `detach` checks the owner and detaches snapshots.
* `stop` reaches the first deferred module and stops scheduling.
* `images` releases workspaces and executable mappings.
* `drop` destroys the entire context, including module buffers, under the lock.
* `unlock` releases the guard and returns from the protected helper.
* `cancel` measures final scheduler cancellation, including any worker joins.

The last interval also includes the branch into cancellation. A sample
does not imply that a worker was running. Compare the phases within each
slow cycle. Percentiles of different phases need not describe the same cycle.

For a contention control, one coordinator loads four independent owners
and calls one entry per owner. Four threads then meet at a barrier and
close one owner each. Only the most recently loaded owner writes trace
ticks. The coordinator rotates submission order and joins all four before
reading the trace or loading another group. Compare the two reports with

```sh
python3 -B close_contention.py indexed-load-close.cftrace --count 1200
python3 -B close_contention.py indexed-load-contended.cftrace --count 1200
```

Each report selects the slowest 1% by total close time. For those same
calls, `excess_ns` compares each interval's mean to its overall mean.
The held interval includes detach, stop, images and drop. A barrier
does not guarantee simultaneous acquisition attempts. These diagnostic
builds add clock reads and must stay separate from production A/B timings.

### Wide integer and floating-point calls

The native scope host also reads a separate `scope_abi.cflib`. Adding
these functions to `contention.cf` would change how the runtime loads
the original eight functions. Both compilers must emit identical bytes
for each input before the harness compares their libraries.

* `callable-wide.csv` compares scoped scalar and batch calls with three
  through eight integer arguments. Each row has a distinct stride and
  each argument position contributes a different weight.
* `callable-f64.csv` covers checked lookup, scoped scalar calls and
  scoped batches with zero through four double arguments. The expected
  values use exactly representable fractions.

Each file contains six alternating process pairs, 100 measured samples
per path and 4,096 results per sample after four warmups. Divide wall
time by the call count for a per-result mean. Its P99 describes batches,
not individual calls. A CPU time of -1 means unavailable. The harness
checks every result outside the timed region.

#### Round 15 measurements

The first Coffee implementation of the 3–8 argument integer batch loop
cost more than the previous C loop. Comparing `c5d555f` with `01720b9`
on two runners per platform, the median change in eight-argument batch
P50 was **+28.7%**. Nine of ten runs slowed down. The corresponding
scalar P50 was flat. Keep the two paths separate in regression reports.

| Win64, eight arguments, ns per result | P50 | P95 | P99 |
| --- | ---: | ---: | ---: |
| First runner, C → Coffee | 4.54 → 6.08 | 4.59 → 6.35 | 8.30 → 9.86 |
| Second runner, C → Coffee | 4.76 → 6.23 | 4.88 → 6.40 | 7.81 → 10.25 |

In the Win64 object, the loop spills the first three arguments and
reloads them into RCX, RDX and R8. It also reloads the output cursor
after each call. Inspect `g_do_call` in `coffee/ir/src/gen_x86_call.cf`
and the register allocator before changing the ABI. Any optimization
must read the full input row before overwriting an aliased output.

Raw comparisons are available for
[Linux](https://github.com/nostalgiatan/coffee/actions/runs/52725795645),
[Windows](https://github.com/nostalgiatan/coffee/actions/runs/52725795678)
and [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52725795660)
while the workflow artifacts are retained.

#### Round 16 measurements

Candidate `d367906d` uses the [indirect call selectors](../../../ir/README.md#loads-feeding-indirect-calls).
Each baseline ran twice on Linux x86-64 and ARM64, Windows x86-64 and
both macOS architectures. Each cell is the median of ten within-job
time changes. Negative values mean less time. Batch percentiles describe
the cost per result in groups of 4,096, while close percentiles describe
400 individual closes across four threads per job.

| Baseline | i64 × 8 P50 | P95 | P99 | f64 × 4 P50 | Close P95 | Close P99 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0.13.1 | +0.57% | -0.30% | -8.65% | +12.02% | +2.49% | -10.87% |
| Round 14 | -0.05% | +2.14% | +5.64% | +6.92% | +14.95% | +12.61% |
| Round 15 | -20.46% | -17.67% | -18.17% | +17.44% | -1.83% | +0.85% |

All ten jobs improved integer batch P50 over round 15. On Linux ARM64
the same path still cost about 4% more than round 14. The typed Coffee
four-double loop cost about 22% more than round 15 on Linux ARM64.

Linux ARM64 close P95 increased 23% and 67% against round 15. On Intel
macOS the first close P99 was flat and the second rose from 580 to
2,295 µs. The candidate-only contention trace for the latter job had a
205 µs P99. It did not reproduce the spike. Compare the same workload
with both builds instrumented before attributing that change to the lock.

[Linux](https://github.com/nostalgiatan/coffee/actions/runs/52732976276),
[Windows](https://github.com/nostalgiatan/coffee/actions/runs/52732976073),
[macOS](https://github.com/nostalgiatan/coffee/actions/runs/52732976093)
and [macOS recovery](https://github.com/nostalgiatan/coffee/actions/runs/52736152051)
contain the round 15 comparisons. Recovery reused the original objects.
For each slot, prefer the original if both results are available at audit time.

### Concurrent close

`close-owners.json` records a separate contention test on the same 512-function
image. Each of four threads loads, calls and closes 100 independent owners.
The test rejects stale calls and repeated close attempts while other owners
reuse registry slots. The times include Python dispatch and scheduling.
Run `python3 -B close_owners.py LIBRARY IMAGE --threads 8 --rounds 500`
to exercise a larger cohort outside the matrix.

On macOS, `interleaved.csv` is a separate control for short-term changes
in runner speed. Both libraries share a process. Each round checks identical
512-function inputs and distinct entry addresses, warms up 512 pairs, then
times 10,000 pairs with fresh owners. The first side alternates within each
512-entry pass and flips for the next pass. Round two reverses library load
order. Wall phases and whole-cycle caller CPU time are in nanoseconds.
`interleaved.json` records the input hash, load order and percentiles.
Keep these results separate from `churn.jsonl` and its fresh-process tails.

`http-pool.csv` compares fresh and pooled HTTP/1.1 connections on both builds.
The previous SDK runs the same client and input as the candidate.
The peer checks accepted socket identities on loopback. Negative sample
indices mark four warmups before the 100 timed requests in each mode.
Round 2 reverses mode order. This excludes TLS and external networks.

The same five paths also run with a scaled product in
`callable-scaled.csv` and independent adjustments to both operands in
`callable-shifted.csv`. The latter exercises ordinary JIT code outside
the binary dispatch plan. Each case uses a separate process.

`web.csv` records a candidate-only loopback check. Two DNS names and
one numeric endpoint share an IP address. Check the TCP identities and
repeat after clearing the client. Every host must reject an untrusted
test certificate. Linux and macOS then compare fresh and reused HTTPS
sessions with a temporary CA file supplied to the client. Clearing happens
before the fresh timer. Windows keeps its system trust store unchanged.
The HTTPS comparison uses the candidate on both sides because the release
baseline lacks this API. No trust settings or public services are required.

Round 1 runs sparse and demand probes on v0.13.1 first. Round 2 starts with
the candidate. See `demand-order.txt` in each artifact. When comparing to
v0.13.1, the report merger checks that matching inputs on a given host have
identical SHA-256 digests and byte counts.

The `scales` probe measures one checked bound map over 65,536 signed
integers with preallocated output. Factors 2, 8 and 1024 exercise shifts,
while 7 uses ordinary multiplication. The harness verifies the complete
output after each call, outside the timed interval. Keep these 100 samples
per factor separate from the Rust benchmark, which allocates its output.

`previous-scope.csv` and `candidate-scope.csv` compare named, bound, scoped
and batched calls against v0.13.1. Each runner measures both sides in the order
recorded in `demand-order.txt`. Local Linux baselines predating the scope API
omit that probe. For 0, 1, 4 and 8 integer arguments, the test rotates the
order of the four paths. It reports percentiles across 100 blocks of 4096
calls, in nanoseconds per call. It checks every result outside the timer.
The zero-argument fixture returns a pure integer constant. It measures
the constant fast path in builds that recognize it. The separate
`embed_scope.c` test counts calls to a stateful function returning the
same value and checks that it still executes for every row.

On Linux, `*-workspace-reload.txt` records live glibc heap before and
after 512 library reloads. Each iteration loads the wide module and
calls three different cold entries and revisits the first before
closing all contexts. This extends the empty-registry unload check.

## Linux

The [workflow](../../../../.github/workflows/runtime-performance.yml) uses
only files in the public Coffee repository, system tools and the Rust standard
library. It has read-only repository access and no external test data. Push
changes under the tracked paths on a `perf/**` branch or run locally from the
root of a clean clone with full history.

```sh
bash coffee/jit/tools/perf/run.sh /tmp/coffee-first 1
bash coffee/jit/tools/perf/run.sh /tmp/coffee-second 2
```

Use fresh output directories and a trusted checkout. These tests execute
native code from the selected commits. Each run builds the compiler from
the committed seed, checks the fixed point, builds static and shared JIT
libraries and builds each revision's Rust host and driver offline. The
candidate is HEAD. The default baseline is v0.13.1. Argument three overrides this baseline.
Argument four adds another comparison with its own ten pairs, starting
in the opposite order. The public jobs use `c817d1f` (v0.13.1) as argument three.
Use `bash coffee/jit/tools/perf/run.sh /tmp/coffee-run 1 c817d1f` to replay.
Both jobs verify both committed candidate compiler seeds and
test the image builder, C embedding ABI, bindings, failures, timeouts
and cleanup before measurement. To replay the initial four-revision
comparison, use the scripts from the measured commit `c26af0b`.

Run on Linux x86-64 with glibc 2.33 or newer, procfs, pidfd support, Git,
Clang, GNU build tools, taskset, GNU time, Python 3.10+ and current stable Rust.
The workflow uses Ubuntu 24.04. Each runner builds independently. Within
a runner the ten-pair probes inherit affinity to one allowed CPU.
The independent demand, lifecycle and contention probes run before
pinning so the worker can execute concurrently. See the
[managed runtime guide](../../../../docs/reference/managed-runtime.md).
Ten process pairs alternate order, starting in opposite directions on the
two runners. Keep the two comparisons separate when hardware differs.

## Reading the artifacts

* Each CSV gives nanoseconds per operation, sample counts, median, nearest
  rank P95 and P99, percentage change relative to A, and the number of
  pairs in which B had a lower median. The JSON files hold all observations.
  A negative change means less time. Check both runs and the pair counts
  before attributing a change to code. For ten observations P95 and P99
  both select the maximum. The reported tails of batch averages describe
  batches, not individual requests.
* Compiler time includes launching the process, verifying and emitting a
  small module (80 samples) or a 256-function pricing workload with
  branches (40 samples, verified object emission). The dynamic C, host
  and Rust probes use each revision's own compiler and runtime format. The dynamic C probe
  reads bytes before timing. Its
  startup total includes opening the library through the first checked
  call. Teardown includes context close and unloading the library.
  `dynamic_cycle` adds those intervals per observation, excluding the hot loop.
* The Rust driver links the archive, creates an owner, registers a callback,
  loads a module, checks the result and closes the owner. The separate
  `rust_first_callback` times the first Rust → Coffee → Rust call on each
  loaded owner. `rust_callback_hot` reuses one owner. The steady checked
  call and callback timers average 4,096 calls. The serial map includes output
  allocation and writing 65,536 integers. Verification of every element
  and vector destruction follow the timed section.
  The Rust run exercises 128 exports before sampling the small module.
  A separate process writes `*-thread.csv` with 32 blocks of 4,096
  checked calls before and after starting and joining an empty thread
  and another 32 with no further thread creation. Both sides use the
  same owner throughout each process. This isolates thread history from
  the cost of loading or compiling the large library.
* The wide module has 128 exported functions sharing a long name prefix.
  Each run checks rejection of a corrupted image and successful reuse of
  that owner. All exports are called and verified between load and close
  timers. Each side has 120 timed observations after warm-up. A second
  module contains 64 KiB of literal data and checks three offsets. Separate
  glibc probes record arena, live allocation and top-chunk sizes before
  and after close across 32 warmups and 512 more iterations. These traces are diagnostic and run outside the timers.
* Worker and sandbox timings include process startup, transfer, execution,
  waiting and reaping. The driver checks the child list after every call
  and verifies descriptor counts at exit. Host timings use the shipped
  Python client on TCP loopback. `host_to_result` starts before spawn and
  includes readiness, connect, ping, module load and the first checked RPC.
  New connections include a ping. Persistent
  request throughput is 1e9 divided by tcp_stream_per_request in ns.
* Each .time file contains user CPU seconds, system CPU seconds and peak
  RSS in KiB for one command. The Rust measurement includes children.
  The .heap files compare live glibc allocations across 512 library reloads
  after 128 warm-ups. Both revisions must pass the heap gate.
  Hashes, revision IDs, tool versions and CPU details accompany the data.

## C ABI and application comparisons

Each side launches 120 fresh C hosts per engine, rotating the starting
engine. The filesystem page cache can be warm. The launch clock starts in
Python immediately before spawning the host. The first timestamp in C is
at main entry. We time RTLD_NOW library open and symbol resolution, then
the first call to compute `quantity * unit + 17`. JIT resolves four API
functions and additionally reads the image, creates an owner and loads
the module in `jit_cold_prepare`. The `first_ffi` clock starts **after**
preparation. It includes checked dispatch for JIT and a function pointer
call for Clang and Coffee AOT. Clock reads matter on this nanosecond scale.
Use `exec_to_result` for the full path. Cleanup and validation follow it.

The [kernel host](kernels/host.c) links each revision's Coffee object
and a separately compiled Clang C object without LTO. Both receive
`-O3`, which selects the current positive optimization level in Coffee.
JIT loads that revision's own optimized module. Every engine uses the
same deterministic column inputs. The host checks signed boundary cases,
every scalar result and both aggregates. There are 160 samples per engine.

| Suffix | Unit | Work |
| --- | --- | --- |
| mix | ns/call | 4,096 short integer transforms, including result stores |
| filter | ns/batch | filter one column and sum matching rows in another |
| branch | ns/batch | three-way scoring with two thresholds |

Each batch spans 65,536 rows. Input generation, correctness checks and
loading are outside kernel timers. Short AOT calls use the direct C ABI.
The `_sorted` variants visit all 16-bit keys in ascending order with fresh
values. Compare them to the random-key probes for sensitivity to ordering.
On Linux `jit_single_branch` and `jit_single_branch_sorted` measure the
same scoring definition in a separate module, after the combined workloads.
Compare each version to its own baseline as the call order also differs.
JIT checks the symbol, signature and context on every invocation. The
gap on a tiny call includes that cost. Inspect the two kernel disassemblies
and the percentiles before attributing a timing change to code generation.

Timing changes are diagnostic on shared runners. A failed semantic check,
wrong result, timeout, missing probe or resource assertion fails the job.
Application-specific loading, input validation, data layout and callback
work still need separate end-to-end measurements.

## Inspect compilation work

After the timed samples, `jit_stages.py` records managed load, bind, checked
call and replacement for pure and mixed units at the 9/10 and 127/128
thresholds, plus a single pure export and both 512-function cases.
`phase_report.py` checks all 88 snapshots against cfprof output in
`work.json`. Inspect decoded and compiled separately. A mixed module
can decode every body before compiling its first entry.
