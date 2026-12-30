# Native macOS runtime comparisons

After the timed runs, a separate candidate library records 1,200 indexed
loads of the same 512-function image in `indexed-load.cftrace`. The native
cfprof reader verifies all eleven child phases and their sum. Use the
trace to locate expensive phases within that build. Its clock reads and
single coordinator make it unsuitable for comparing absolute latency
against the uninstrumented baseline. The SDK does not export this probe.

The [CI workflow](../../../../../.github/workflows/perf-macos.yml) bootstraps
`c817d1f` (v0.13.1) and HEAD independently on x86-64 Linux. Both builds use the same
checkout for the Coffee and C test programs. Each compiler produces verified
Mach-O objects and runtime modules for both macOS architectures. The portable
JIT suite tests both implementations before timing, including failures,
timeouts and recovery. Its worker runs in a separate process without a sandbox.

To reproduce from a full clone, run the following in the repository root
on x86-64 Linux. Transfer the complete output tree to the macOS test host,
including the revision files and manifests.

```sh
bash coffee/jit/tools/perf/macos/build.sh /tmp/coffee-objects
```

Use separate native runners for rounds 1 and 2. On Apple Silicon select
`macos-26`, and on Intel use `macos-15-intel`. Each run requires a fresh
output directory, Python 3 and Xcode command line tools. Compare both builds
on the same OS image within each round. The report reader accepts historical
macOS 15 Arm results in a separate directory and rejects mixed Arm images.

```sh
bash coffee/jit/tools/perf/macos/native.sh /tmp/coffee-objects /tmp/results-1 macos-26 1
```

Each runner alternates ten pairs, with opposite initial order in round 2.
The CSV gives nanoseconds, median and nearest rank P95 and P99. Negative
changes mean lower latency. A percentage is blank if the baseline is zero.
A single call can be shorter than a timer tick. Read the aggregate first
result including startup and the batch averages alongside single calls.

* Fresh processes use first.c. Each side and engine gets 120 launches.
  The Python parent and all native probes convert `mach_absolute_time`
  ticks to nanoseconds with `mach_timebase_info`. A single call still
  includes timer overhead and can be shorter than a hardware tick.
  JIT preparation includes reading the module, creating the owner and
  loading the module. Process launch includes normal OS and dyld costs.
  No filesystem or OS caches are flushed.
* The common C harness checks Clang, Coffee AOT and checked JIT on identical
  random and sorted inputs. Mix is the average per 4,096-call batch. Filter
  and branch are durations per 65,536-row column.
  Each process also measures 16 loads, first calls and closes per CFL2
  profile. Both profiles use the same `cold.cf` input compiled at `-O1`.
* The threaded portable JIT probe loads a host callback module from memory
  and times 128 owner cycles after 16 warmups per process. Hot samples are
  averages of 4,096 checked calls. The JSON includes live heap and resident
  memory snapshots in bytes, process peak RSS in bytes, cumulative user and
  system CPU in microseconds and file descriptor counts. Compute end minus
  start within one process. After the timed phase, middle and late sample
  another 512 and 1,024 owner lifetimes respectively, with one checked
  call each. A resident memory change alone does not prove a
  leak. The descriptor count must balance. The probe checks for outstanding
  children, while the portable regression suite separately checks worker
  reaping.
* Each architecture and runner produces a separate artifact. Compare
  versions within a runner. The machine model, versions and artifact hashes
  travel with the samples. macOS scheduling and clock speeds may vary.
