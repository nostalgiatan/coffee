# dev3 platform measurements

[简体中文](dev3-platform.zh-CN.md)

This development branch compares two compiler revisions against
[dev2](https://github.com/nostalgiatan/coffee/commit/9b7a0b5fb26803946fed255b824eaa62f986ad14). It keeps the dev2 version string until release preparation. Identify binaries by commit and digest.

| Candidate | Native validation | Two runtime comparisons per target |
| --- | --- | --- |
| [4fe5e67](https://github.com/nostalgiatan/coffee/commit/4fe5e67d985a8b8d53b4e10c508327f716385430) | [CI](https://github.com/nostalgiatan/coffee/actions/runs/52256399261) · [JIT](https://github.com/nostalgiatan/coffee/actions/runs/52256398484) | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52256398634) · [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52256398477) · [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52256398594) |
| [7924f1b](https://github.com/nostalgiatan/coffee/commit/7924f1b22f2ffe177f486ce57f2ee490fae0f91d) | [CI](https://github.com/nostalgiatan/coffee/actions/runs/52261848338) · [JIT](https://github.com/nostalgiatan/coffee/actions/runs/52261853839) | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52261847981) · [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52261847797) · [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52261847948) |

The first candidate's [ARM64 round 1](https://github.com/nostalgiatan/coffee/actions/runs/52267376476/job/161635601426)
used the original cross-build artifact and the unmodified native harness
after the original runner failed to start. The upload completed with ZIP
SHA-256 `51f18fe28f49e68a9bec97cd8ec8522a051647ad6587371c4ec1cd993774a693`.
A separate install-name experiment in the same job failed **after**
upload because the shell rejected an empty array. No install-name
comparison is included. Both candidates passed all 10 CI jobs and all
6 unified JIT jobs.

## What the builds prove

The first candidate adds cross-target CFL2 inspection, Mach-O dynamic
libraries and access to all 47 named cfjit.dll exports from the PE linker.
The second adds a [Windows compiler bootstrap](../../coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler)
and explicit selection of import libraries for COFF links. Linux builds
the Windows compilers, then each native Windows host rebuilds its own
compiler twice with an empty PATH. All three hashes matched per target.

| Windows target | SHA-256 of coffee2.exe |
| --- | --- |
| x86-64 | `4a0396e04e1fa1a17a22630175eae93bf0cb90c45d207d835917836956e270c7` |
| ARM64 | `339217876fcb3a96e5f5d3ebb43f4db08183945901494a127553ed4615d6e67d` |

The [Mac smoke test](../../coffee/platform/macos/smoke.sh) compares default
and strict output for the same source. It also checks the SDK fallback
for an unsupported import. The [dylib test](../../coffee/ld/tests/test_mach_shared.py)
verifies the export trie, code signature, native calls, visibility and
conversion from a portable CFL2 file after removing the source. Building
the entire SDK and linking the native JIT probes still require C tools.

## Local Windows compiler measurements

Each row of the [local sample summary](dev3-compiler-windows.csv) covers
100 process pairs with alternating order. The second run reverses the
case order. Times are milliseconds from launching the process through
exit, including the harness. The inputs were the released dev2 x64
compiler and the x64 bootstrap above, with PATH empty. This measures the
combined toolchain change, including the host adapter. All DLL and CFL2
outputs matched byte for byte.

* `startup` runs `--version`. `check` checks a previously built runtime
  module with `--check-lib image.cflib --entry=price`.
* `dll` and `runtime` compile [plugin.cf](../../coffee/jit/tests/win64/plugin.cf)
  with `--verify -j 1` and either `--shared` or `--emit-lib=runtime`.
* DLL build P50 went from 32.27 to 31.39 ms and from 31.67 to 31.01 ms.
  Runtime emission P50 improved by 1.70% and 1.52%, but its P99 moved
  in opposite directions (−17.17% and +38.76%). Startup P50 changed
  by +0.11% and −1.03%. More runs are needed to resolve tail behaviour.

As an application check, both compilers produced identical x64 images for
`cfquery` and `cfserver`. Only the query program ran. It counted 20,000
numeric matches in 30,000 JSONL rows, excluding string values, and
rejected a duplicate key in strict mode. Over 100 pairs per run, query
build P50 changed from 120.36 to 119.87 ms and 120.22 to 119.53 ms.
P99 changed from 149.84 to 146.31 ms and 144.61 to 152.00 ms.

In a separate local check, the compiler produced 13 target-specific
runtime modules for Linux, FreeBSD, Windows and macOS, including the
Linux MS ABI and both RISC-V profiles. Inspection recovered each target.
All 13 matching checks succeeded and all 156 cross-target checks failed.

Another fixture exported 2,144 functions with shared name prefixes. A
single portable module yielded reproducible x64 and ARM64 DLLs and
dylibs, plus x86-64, ARM64 and RISC-V Linux shared libraries. The host
checked the export names in all seven files and called each x64 Windows
function. The large Windows DLL build took about 97–98 ms on both
compilers, with a median observed peak working set of 25.82 MiB for dev2
and 25.35 MiB for the candidate (36 pairs in each of two runs).

A separate Windows host used the released dev2 cfjit.dll with a fresh
512-function module emitted by the candidate. After 512 warmups it
opened and closed 20,000 owners, checked both named and bound calls and
rejected a stale binding in every new owner. The Python host sampled 148
handles throughout. RSS rose by 708 KiB and private memory by 1,244 KiB
over the measured interval. These process-wide counters include the
harness and fluctuated during the run. They cannot rule out a slow leak.
Repeating the check with the dev2 compiler produced the same module
digest, handle count and changes in RSS and private memory.

## Runtime controls

[Timing distributions](dev3-timings.csv) include the 512-function cycle,
zero-argument FFI and selected paired probes. A is dev2, B the candidate.
Times are nanoseconds. Positive changes mean slower execution.
[Fresh-process results](dev3-fresh.csv) give the median cycle on each
side and the median of six paired percentage changes for each job.
[Resource deltas](dev3-resources.csv) compare the first and last sample
over 512 cycles, in bytes, CPU nanoseconds or counts. Blank counters
were unavailable. macOS supplies peak RSS only.

Over 512 cycles on the second candidate, Linux RSS grew by 164 KiB
and heap usage grew by 4,256 bytes in each run. On Windows the RSS
changes were −116 KiB and +88 KiB. Windows handle counts and Unix file
descriptor counts ended where they started.

Use the [public harness](../../coffee/jit/tools/perf/README.md) for the
full matrix. The first demand probe starts with dev2 and the second
starts with the candidate. The report checks revisions, order, image
lengths, SHA-256 digests and sample counts.

These commits leave JIT source unchanged. Linux libcfjit.so and Windows
cfjit.dll were identical within each pair. The Mac jobs used matching
Coffee objects and module bytes but linked their dylibs separately with
Clang. Do not infer a change in the JIT from individual hosted-runner
tails. For example, the first candidate's Intel Mac cycle P50 moved
−27.95% and +54.78%, while its fresh-process comparisons moved −3.82%
and −5.99%. A fixed host would help separate scheduling effects from
actual regressions.

The second candidate's Apple silicon 512-function cycle P99 rose by
69.26% and 236.80% relative to dev2. Fresh-process median cycle changes
were +12.10% and +4.02%. This remains a performance concern. As a
[control](dev3-mac-control.csv), compare the same candidate-side library
and module from the [last dev2 development run](https://github.com/nostalgiatan/coffee/actions/runs/52217592347).
Both SHA-256 values match on each Mac architecture. On ARM64 the same
bytes produced P99 values of 1.057 and 2.943 ms in that earlier run,
then 0.994 and 1.428 ms here. This control compares separate jobs.
It cannot isolate the cause or replace the within-job comparison.

In the five slowest of 100 cycles per Apple silicon job, the median
fraction of the candidate cycle spent loading was 85.4% and 85.5%
(dev2 measured 89.7% and 88.2%). The load P99 went from 536 to 841 µs
and from 366 to 1,240 µs. Profile loading first on a dedicated host.
These fractions use individual cycles, not the ratio of two percentiles.


## Apple silicon install-name control

The [follow-up run](https://github.com/nostalgiatan/coffee/actions/runs/52430925236)
recreated both inputs from dev2 and 7924f1b. It reproduced the distinct
library hashes when the linker used the output paths as install names.
With the same `@rpath/libcfjit.dylib` install name, both libraries hashed
to `9a1a948470a50fb782203af4a8bfc404fa767e5dcce9c7fc04b84ce4e747652f`.

Each row uses six pairs of fresh processes with alternating launch order.
The percentages are medians of within-pair changes, measured on 512
functions. Each process supplies a 100-cycle distribution.

| Link mode in execution order | Cycle P50 change | Cycle P99 change |
| --- | ---: | ---: |
| Original, round 1 | +4.18% | +9.94% |
| Common name, round 1 | −10.57% | +0.80% |
| Common name, round 2 | +1.05% | −11.83% |
| Original, round 2 | +6.25% | +35.23% |

The public Mac harness now verifies the install names before timing.
The identical libraries still had different latency distributions.
This controls a build difference and does not establish a runtime speedup.
