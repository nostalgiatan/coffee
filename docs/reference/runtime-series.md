# Compiler, runtime and C ABI comparisons

Two independent runners compared `d3b37c5` with `20caa17`. Each cell shows
the P50 change for runner 1 / runner 2. Negative percentages mean less time.
Runtime load starts with the image in memory. Filter processes a random batch
of 65,536 rows. The tests time single calls and process startup separately.

| Native host | Runtime load | JIT filter |
| --- | ---: | ---: |
| [Linux x86-64](https://github.com/nostalgiatan/coffee/actions/runs/52075413714) | −14.41% / −17.54% | −23.85% / −23.88% |
| [Windows x64](https://github.com/nostalgiatan/coffee/actions/runs/52075413711) | −10.08% / −12.49% | −19.86% / −20.04% |
| [macOS on Apple Silicon](https://github.com/nostalgiatan/coffee/actions/runs/52075413715) | −47.08% / −47.74% | −21.14% / −21.57% |
| [macOS on Intel](https://github.com/nostalgiatan/coffee/actions/runs/52075413715) | −55.99% / −44.13% | −16.87% / −16.32% |

Close latency, three-way scoring and some tails still regress. See
[stability and interpretation](#stability-and-interpretation).

## Reading the measurements

The [Windows](../../coffee/jit/tools/perf/windows/README.md) and
[macOS](../../coffee/jit/tools/perf/macos/README.md) jobs test native
loading, C ABI calls, checked JIT and column kernels on Win64, Apple
Silicon and Intel Macs. See [native timings](runtime-native.csv) and
[resource counters](runtime-native-resources.csv). The wider Rust,
sandbox, compilation and TCP tests run on Linux x86-64.

The [Linux harness](../../coffee/jit/tools/perf/README.md) needs a
trusted Coffee checkout on x86-64 Linux. It uses generated fixtures, the
Coffee SDK and system tools. LLVM sources and external applications are
unnecessary. The compiler still builds from the two Coffee seeds.

The [Linux latencies](runtime-series.csv) contain nanoseconds, P50, nearest-rank
P95/P99, changes relative to A and the count of pairs with a lower median
on B. The [resources](runtime-resources.csv) give per-command medians
and live heap across reloads. Each row identifies both commits, runner
CPU and Actions run. Each Linux job built its own binaries, pinned measurements
to a single logical CPU and alternated ten pairs. The second job reversed
the starting order. Keep runners separate. Shared machines can affect
both medians and tails.

In both timing CSVs, `n` counts samples per side. Columns `a50` through
`a99` describe the baseline and `b50` through `b99` the candidate.
`pairs_faster` counts pairs where the candidate median was lower.
For the final results filter on candidate `20caa17070e0` and baseline
`d3b37c5501c6`. Both Windows measurements use the MSVC DLL build.
The Windows ARM64 and Linux ARM64 CI tests cover correctness only.

## Incremental results

The [earlier baseline](runtime-linux.md) covers the initial version,
the three changes through `6c64d5f` and the first public runtime series.
The current series starts at `d3b37c5`. Changes below are P50 in runner
order. They cannot be added to estimate the final change.

| Candidate | Change | Measured effect |
| --- | --- | --- |
| [41a8607](https://github.com/nostalgiatan/coffee/actions/runs/52068560105) | Pack live parts of newly linked images and reuse symbol storage | Callback cycle −5.54% / −4.55%, context close −28.89% / −27.17% |
| [c9d1ed6](https://github.com/nostalgiatan/coffee/actions/runs/52068843376) | Reuse IR and traversal storage across entry checks | Load −5.65% / −5.70%, context close +51.67% / +47.72% |
| [cd71141](https://github.com/nostalgiatan/coffee/actions/runs/52069505532) | Repeat against 41a8607 with the expanded C and Rust probes | Load −5.21% / −5.19%, teardown +9.46% / +8.68% |
| [af35dca](https://github.com/nostalgiatan/coffee/actions/runs/52069687493) | Decode the runtime format from an owned byte buffer | 64 KiB payload load −16.52% / −15.98%, wide close +426.59% / +513.32% |
| [9177064](https://github.com/nostalgiatan/coffee/actions/runs/52070161974) | Skip loop analysis when all edges go forward | Branch-heavy compile −1.48% / −2.40%, 20/20 pairs, identical object hashes |
| [40f5f78](https://github.com/nostalgiatan/coffee/actions/runs/52070504120) | Reserve module and fresh export spelling storage | Wide load −4.32% / −5.49%, wide close −26.74% / −25.20% |
| [5afabed](https://github.com/nostalgiatan/coffee/actions/runs/52070895224) | Fold a short-circuit signed interval to one unsigned comparison | AOT filter −23.37% / −15.75%, JIT filter −17.87% / −23.82% |
| [6fb49f7](https://github.com/nostalgiatan/coffee/actions/runs/52071357577) | Release staging bytes after copying and sealing executable pages | Wide close −18.19% / −17.16%, wide load −2.24% / −1.79% |
| [c7deaea](https://github.com/nostalgiatan/coffee/actions/runs/52071789653) | Trial alignment of x86-64 JIT entries | Random branch −0.21% / −0.59%, only 6/10 faster pairs each |
| [4b95f14](https://github.com/nostalgiatan/coffee/actions/runs/52072298933) | Restore original alignment and add an isolated scoring function | Against series start, random branch +2.35% / +3.66% alongside other exports, −0.03% / −0.08% alone |
| [89d8fc8](https://github.com/nostalgiatan/coffee/actions/runs/52073174247) | Qualify runtime output paths and add target checks | Runtime profile load +0.21% / −0.54% against 406d929 |
| [b78fc17](https://github.com/nostalgiatan/coffee/actions/runs/52074134611) | Check both committed seeds, cross-built Windows images, fresh Win64 processes and extended Mac owner churn | Same production sources as 89d8fc8, Windows first call regressed |
| [5cd0f4a](https://github.com/nostalgiatan/coffee/actions/runs/52074967153) | Keep emission order in MSVC JIT core | Fresh Windows JIT first call −61.29% / −63.24% against a563f92 |
| [20caa17](https://github.com/nostalgiatan/coffee/actions/runs/52075413714) | Pin both seeds and repeat against the series baseline | Final results below |

### Why these changes help

* Image alignment gaps and unresolved slots need no second copy into a
  fresh zeroed mapping. The loader keeps the full RX range for special
  stubs. Existing images retain the general linker. Calls still compare
  complete spellings, check signatures and reserve the correct generation.
* The compact reader copies the caller's bytes once before checking and
  decoding them. It avoids expanding every runtime input byte to a machine
  integer. A portable directory still needs the text representation.
  Checksum, canonical variable length encoding, section limits and range
  checks remain in place. The caller can reuse its storage after return.
* The wide module exposed allocator effects. In the separate glibc trace
  for runner 2 of `40f5f78`, the final close reduced the arena from
  1,019,904 to 573,440 bytes on A and from 864,256 to 573,440 bytes on B.
  Less memory returned at close coincided with lower latency. A heap
  snapshot alone cannot attribute the whole difference to heap trimming.
  The test leaves allocator defaults intact.
* Following the early-exit pattern in LLVM loop pass scheduling, a scan
  of live terminators proves an all-forward graph cannot cycle. Any
  backward or self edge takes the full path. This only affects source
  compilation. A preoptimized module skips this optimization pipeline.
* For signed i64 bounds with `lo < hi`, wrapping subtraction maps
  `lo <= x && x < hi` to `unsigned(x - lo) < unsigned(hi - lo)`.
  The bypassed block must contain only the upper comparison and branch.
  Both failure paths must deliver identical arguments. The transformation
  rejects an additional use of the comparison and leaves conditional
  memory accesses conditional. The filter disassembly now has a subtraction
  and one unsigned branch for the interval. A separate three-way JIT
  score slowed by 4.45% / 8.42% in the same experiment. The AOT score
  instruction bytes were identical. Placement and prediction effects
  remain hypotheses, and the JIT score needs separate investigation.

### Windows first call and COFF function placement

Before the layout change, [two Windows jobs](https://github.com/nostalgiatan/coffee/actions/runs/52074134732)
found a fresh-process checked JIT first-call slowdown of 44.30% and
38.27% from the series start. Hot calls changed by −0.50% and +0.37%.
A local diagnostic with the same code and different section names found
four page faults on the first checked call after DLL reload, falling to
one with emission order. Extra faults during export lookup also depend
on where the export table falls across pages.

By default LINK sorts the suffix of each `.text$<name>` section. This
can separate related helpers. The [MSVC build](../../coffee/jit/tools/build-win64.ps1)
now asks for `--coff-order=source` on the core object. The compiler inserts
a fixed-width ordinal ahead of the function name. Other objects keep their
usual names. It does not touch pages ahead of the timer, change DLL
exports or remove a dispatch check.

[Isolated Windows comparison](https://github.com/nostalgiatan/coffee/actions/runs/52074967153)
from `a563f92` to `5cd0f4a`. Fresh-call P50 / P95 / P99 in µs and
other P50 results follow. Every pair improved the fresh and reload calls.
Whole process P99 still rose by 0.59% and 3.59%.

| Metric | Runner 1 | Runner 2 |
| --- | --- | --- |
| Fresh JIT first call | 6.2 / 7.7 / 12.5 → 2.4 / 4.5 / 4.9 | 6.8 / 13.3 / 15.2 → 2.5 / 4.0 / 4.9 |
| First call after reload (µs) | 4.80 → 1.90 (−60.42%) | 6.55 → 2.40 (−63.36%) |
| Hot call (ns) | 127.32 → 127.27 (−0.04%) | 204.14 → 197.92 (−3.04%) |
| DLL open to first result (µs) | 948.15 → 914.75 (−3.52%) | 1,218.45 → 1,177.35 (−3.37%) |
| Full reload cycle (µs) | 840.40 → 806.00 (−4.09%) | 1,276.65 → 1,226.00 (−3.97%) |

### Selecting an image for a host

The two profiles have different contracts. Use a portable library for
supported static imports and a runtime image for the richer host-specific
module path. See [format, flags and compatibility](ir-object.md).
The baseline below predates runtime v1. Its CPU label could read `any`
for conditional sources. Starting with the 0.13 development series, every
runtime module declares its build CPU, OS, ABI and ISA profile. A matching
filename alone cannot establish compatibility.

```sh
coffee2 plugin.cf -j 1 --target=x86_64-windows --verify --emit-lib=runtime
coffee2 --check-lib plugin.runtime.x86_64-windows.cflib --target=x86_64-windows
```

Pin a custom path with `-o` when migrating scripts or building multiple
feature sets for the same target. Keep the profile, target, features,
compiler revision and content digest in the build manifest. Verify on the
build machine and run a native host and worker test before deployment.
A successful standalone decode does not link imports or run initializers.
The host must keep its own loader checks.

The small `cold.cf` runtime fixture illustrates why size varies by OS.
Local x86-64 inspection found 662 bytes on Linux and 196 on Windows with
identical function payloads. The Linux minimum runtime contributed 397
additional bytes of names, 65 of literals and four of global descriptors
after function pruning. Removing that metadata would require proving
that no surviving reference, debug record or linked module needs it.

## Direct comparison with the series baseline

[Run 52075413714](https://github.com/nostalgiatan/coffee/actions/runs/52075413714)
compared `d3b37c5` with `20caa17` on AMD EPYC 9V45 96-Core Processor (1) and
Intel(R) Xeon(R) 6973P-C (2). Each runner measured 77 metrics per
comparison. Select `series-candidate` in the CSV for these pairs. The
`previous-candidate` rows measure the most recent source change separately.


## P50 from baseline to candidate

| Metric | Runner 1 | Runner 2 |
| --- | ---: | ---: |
| compile_sample (ms) | 7.12 → 7.28 (+2.21%) | 6.98 → 6.97 (-0.05%) |
| compile_branches (ms) | 8.36 → 8.26 (-1.18%) | 8.26 → 8.06 (-2.40%) |
| dynamic_to_first (µs) | 424.93 → 392.03 (-7.74%) | 445.09 → 412.24 (-7.38%) |
| load_ns (µs) | 368.59 → 336.47 (-8.71%) | 407.83 → 377.43 (-7.45%) |
| dynamic_teardown (µs) | 50.20 → 50.57 (+0.73%) | 21.38 → 21.28 (-0.48%) |
| dynamic_cycle (µs) | 474.80 → 443.60 (-6.57%) | 466.25 → 434.05 (-6.91%) |
| close_ns (µs) | 9.02 → 8.01 (-11.17%) | 6.58 → 6.07 (-7.81%) |
| payload_load (µs) | 1,302.57 → 1,076.70 (-17.34%) | 1,101.31 → 927.12 (-15.82%) |
| wide_load (µs) | 741.35 → 718.34 (-3.10%) | 741.46 → 706.41 (-4.73%) |
| wide_close (µs) | 5.90 → 21.79 (+269.43%) | 4.59 → 10.95 (+138.65%) |
| wide_load_close (µs) | 747.10 → 740.49 (-0.89%) | 745.96 → 717.82 (-3.77%) |
| callback_cycle (µs) | 76.25 → 67.84 (-11.03%) | 91.85 → 79.02 (-13.97%) |
| rust_map_64k (µs) | 78.65 → 79.29 (+0.82%) | 78.67 → 78.59 (-0.09%) |
| worker (µs) | 610.99 → 595.33 (-2.56%) | 411.07 → 392.90 (-4.42%) |
| sandbox (µs) | 734.38 → 686.95 (-6.46%) | 505.36 → 476.31 (-5.75%) |
| host_to_result (µs) | 2,136.58 → 2,042.20 (-4.42%) | 1,765.36 → 1,666.41 (-5.60%) |
| tcp_load (µs) | 826.24 → 781.40 (-5.43%) | 753.63 → 707.56 (-6.11%) |
| tcp_new_ping (µs) | 126.81 → 124.45 (-1.86%) | 64.70 → 62.53 (-3.35%) |
| tcp_call (µs) | 24.26 → 24.29 (+0.10%) | 12.78 → 12.75 (-0.28%) |
| host_shutdown (µs) | 319.43 → 283.52 (-11.24%) | 170.87 → 163.66 (-4.22%) |
| first_ns (ns) | 351.00 → 331.00 (-5.70%) | 400.50 → 352.00 (-12.11%) |
| hot_ns_per_call (ns) | 72.13 → 73.02 (+1.22%) | 76.14 → 76.04 (-0.14%) |
| rust_first_callback (ns) | 290.00 → 280.00 (-3.45%) | 446.50 → 412.50 (-7.61%) |
| rust_callback_hot (ns) | 95.32 → 96.00 (+0.71%) | 105.89 → 106.26 (+0.35%) |
| rust_call (ns) | 74.82 → 75.80 (+1.31%) | 79.79 → 81.76 (+2.47%) |
| aot_filter (µs) | 271.06 → 217.79 (-19.65%) | 283.22 → 237.02 (-16.31%) |
| jit_filter (µs) | 284.42 → 216.60 (-23.85%) | 287.69 → 219.01 (-23.88%) |
| jit_branch (µs) | 278.34 → 286.50 (+2.93%) | 275.29 → 294.83 (+7.10%) |
| jit_filter_sorted (µs) | 44.14 → 31.58 (-28.46%) | 42.25 → 34.10 (-19.30%) |
| jit_branch_sorted (µs) | 36.40 → 47.36 (+30.11%) | 44.00 → 44.68 (+1.55%) |
| jit_single_branch (µs) | 272.13 → 276.49 (+1.60%) | 291.69 → 291.98 (+0.10%) |
| jit_single_branch_sorted (µs) | 34.50 → 32.97 (-4.41%) | 43.81 → 43.81 (-0.00%) |
| profile_portable_load (µs) | 38.58 → 30.68 (-20.48%) | 44.07 → 33.56 (-23.83%) |
| profile_runtime_load (µs) | 41.64 → 35.64 (-14.41%) | 47.24 → 38.95 (-17.54%) |
| profile_portable_first (µs) | 0.17 → 0.17 (+0.00%) | 0.20 → 0.19 (-3.55%) |
| profile_runtime_first (µs) | 0.17 → 0.17 (+0.00%) | 0.20 → 0.19 (-6.91%) |
| profile_portable_close (µs) | 5.36 → 4.99 (-6.92%) | 3.42 → 3.02 (-11.69%) |
| profile_runtime_close (µs) | 5.14 → 5.23 (+1.67%) | 3.25 → 3.25 (+0.23%) |

Each engine column below gives candidate P50 / P95 / P99. AOT and JIT
run the same Coffee source. Direct C ABI calls and checked JIT dispatch
have different safety and lifetime costs. All three engines receive the
same inputs and use the same integer algorithms.


## Runner 1 C ABI and application results

| Metric | Clang C | Coffee AOT | Coffee JIT |
| --- | ---: | ---: | ---: |
| exec_to_main (µs) | 407.14 / 479.65 / 558.84 | 404.17 / 506.14 / 584.42 | 401.06 / 486.24 / 563.34 |
| cold_open (µs) | 45.33 / 56.95 / 75.64 | 35.18 / 45.44 / 64.57 | 53.42 / 70.86 / 98.80 |
| cold_resolve (ns) | 1,683.00 / 1,843.00 / 2,093.00 | 1,792.00 / 2,053.00 / 2,483.00 | 2,048.00 / 2,323.00 / 2,573.00 |
| first_ffi (ns) | 40.00 / 40.00 / 41.00 | 60.00 / 61.00 / 61.00 | 952.00 / 2,084.00 / 2,274.00 |
| open_to_result (µs) | 47.09 / 58.67 / 77.30 | 37.03 / 47.34 / 66.50 | 264.03 / 321.57 / 343.83 |
| exec_to_result (µs) | 462.16 / 532.14 / 614.50 | 446.58 / 550.91 / 631.00 | 676.57 / 837.00 / 885.23 |
| mix (ns) | 0.99 / 1.21 / 3.01 | 1.10 / 1.18 / 3.85 | 80.26 / 84.98 / 89.13 |
| filter (µs) | 196.10 / 214.04 / 227.97 | 217.79 / 239.00 / 255.67 | 216.60 / 234.26 / 253.59 |
| filter_sorted (µs) | 15.78 / 16.25 / 16.37 | 30.34 / 32.40 / 39.57 | 31.58 / 32.22 / 47.38 |
| branch (µs) | 254.92 / 271.96 / 281.43 | 286.51 / 307.00 / 327.15 | 286.50 / 326.00 / 356.70 |
| branch_sorted (µs) | 31.75 / 36.02 / 45.33 | 43.80 / 51.21 / 55.91 | 47.36 / 54.64 / 65.80 |

JIT preparation alone took 206.06 / 256.33 / 278.31 µs.


## Runner 2 C ABI and application results

| Metric | Clang C | Coffee AOT | Coffee JIT |
| --- | ---: | ---: | ---: |
| exec_to_main (µs) | 334.12 / 373.45 / 387.88 | 330.61 / 376.68 / 408.75 | 327.43 / 367.83 / 405.70 |
| cold_open (µs) | 28.14 / 34.58 / 48.69 | 22.36 / 27.47 / 44.36 | 33.30 / 38.57 / 49.72 |
| cold_resolve (ns) | 1,172.50 / 1,240.00 / 1,284.00 | 1,319.50 / 1,593.00 / 1,899.00 | 1,506.00 / 1,610.00 / 1,763.00 |
| first_ffi (ns) | 36.00 / 38.00 / 38.00 | 44.00 / 46.00 / 52.00 | 874.50 / 1,283.00 / 1,734.00 |
| open_to_result (µs) | 29.37 / 35.82 / 49.92 | 23.74 / 28.89 / 45.85 | 183.24 / 218.61 / 242.70 |
| exec_to_result (µs) | 367.91 / 405.72 / 426.28 | 359.18 / 407.01 / 439.85 | 517.86 / 585.33 / 633.42 |
| mix (ns) | 0.67 / 0.74 / 0.85 | 0.91 / 0.93 / 0.97 | 86.67 / 90.09 / 91.77 |
| filter (µs) | 175.65 / 186.31 / 194.83 | 237.02 / 248.51 / 264.79 | 219.01 / 230.47 / 237.90 |
| filter_sorted (µs) | 15.08 / 19.60 / 23.62 | 33.94 / 35.13 / 41.11 | 34.10 / 35.38 / 40.91 |
| branch (µs) | 219.71 / 230.18 / 234.67 | 287.83 / 301.36 / 310.73 | 294.83 / 307.72 / 315.53 |
| branch_sorted (µs) | 24.92 / 25.39 / 31.64 | 43.84 / 48.65 / 52.21 | 44.68 / 55.52 / 68.03 |

JIT preparation alone took 146.90 / 177.61 / 204.92 µs.


## Runtime latency distributions in microseconds

| Metric | 1 baseline | 1 candidate | 2 baseline | 2 candidate |
| --- | ---: | ---: | ---: | ---: |
| dynamic_to_first | 424.93 / 464.05 / 491.59 | 392.03 / 441.11 / 463.78 | 445.09 / 507.82 / 544.14 | 412.24 / 440.68 / 451.03 |
| dynamic_teardown | 50.20 / 57.69 / 65.43 | 50.57 / 56.92 / 65.75 | 21.38 / 27.84 / 39.92 | 21.28 / 24.57 / 34.10 |
| wide_close | 5.90 / 6.55 / 8.54 | 21.79 / 23.75 / 24.34 | 4.59 / 5.62 / 13.73 | 10.95 / 12.64 / 18.10 |
| rust_map_64k | 78.65 / 109.74 / 115.88 | 79.29 / 114.77 / 125.11 | 78.67 / 92.29 / 93.78 | 78.59 / 79.89 / 86.01 |
| worker | 610.99 / 910.49 / 987.48 | 595.33 / 908.84 / 975.71 | 411.07 / 566.61 / 616.35 | 392.90 / 515.85 / 602.99 |
| sandbox | 734.38 / 910.09 / 975.75 | 686.95 / 830.33 / 898.43 | 505.36 / 650.27 / 686.28 | 476.31 / 606.57 / 648.77 |
| host_to_result | 2,136.58 / 2,571.76 / 2,571.76 | 2,042.20 / 2,358.38 / 2,358.38 | 1,765.36 / 2,008.00 / 2,008.00 | 1,666.41 / 1,834.09 / 1,834.09 |
| tcp_new_ping | 126.81 / 227.17 / 270.96 | 124.45 / 204.73 / 240.09 | 64.70 / 161.70 / 194.41 | 62.53 / 166.89 / 228.99 |
| tcp_ping | 23.20 / 29.15 / 54.78 | 23.20 / 25.57 / 54.55 | 11.56 / 13.66 / 30.86 | 11.52 / 12.86 / 31.17 |
| tcp_call | 24.26 / 26.91 / 39.23 | 24.29 / 28.27 / 47.46 | 12.78 / 15.25 / 29.12 | 12.75 / 15.54 / 29.64 |

Runner 1 sustained 41,132 → 40,778 sequential ping requests/s.

Runner 2 sustained 80,206 → 81,169 sequential ping requests/s.

## Median CPU seconds and peak RSS in KiB

| Runner | Probe | Side | User | System | Peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | dynamic | series | 0.050 | 0.000 | 3,392 |
| 1 | rust | series | 0.060 | 0.020 | 6,408 |
| 1 | kernels | series | 0.060 | 0.000 | 4,218 |
| 1 | dynamic | candidate | 0.050 | 0.000 | 3,414 |
| 1 | rust | candidate | 0.050 | 0.020 | 5,736 |
| 1 | kernels | candidate | 0.060 | 0.000 | 4,042 |
| 2 | dynamic | series | 0.050 | 0.000 | 3,392 |
| 2 | rust | series | 0.060 | 0.010 | 6,378 |
| 2 | kernels | series | 0.060 | 0.000 | 4,186 |
| 2 | dynamic | candidate | 0.050 | 0.000 | 3,372 |
| 2 | rust | candidate | 0.060 | 0.010 | 5,740 |
| 2 | kernels | candidate | 0.060 | 0.000 | 4,044 |

Runner 1 live heap after 128 warm-ups and after another 512 reloads (bytes)
* series 22032 → 23120
* candidate 22032 → 23120

Runner 2 live heap after 128 warm-ups and after another 512 reloads (bytes)
* series 22032 → 23120
* candidate 22032 → 23120

## Native results outside Linux

Each workflow built both revisions on Linux and verified the committed
seeds. Each pair ran natively on one machine using the same Coffee and C
input sources. Rounds 1 and 2 used different machines. The column kernels
process 65,536 rows. A fresh process measures one result per launch, 120
per side and engine on each runner. OS caches may be warm. First FFI
excludes process start, library open, symbol lookup and JIT preparation.
The complete launch-to-result interval includes those stages. The checked
JIT and the direct C ABI have different dispatch costs. A clock tick can
exceed one call. Use batch timings to judge steady-state throughput.


### [macos-arm64](https://github.com/nostalgiatan/coffee/actions/runs/52075413715)


#### P50 change on macos-arm64

| Metric | Runner 1 | Runner 2 |
| --- | ---: | ---: |
| jit_exec_to_result (µs) | 3,725.62 → 4,012.38 (+7.70%) | 3,934.50 → 3,851.67 (-2.11%) |
| jit_open_to_result (µs) | 603.46 → 541.69 (-10.24%) | 585.52 → 551.23 (-5.86%) |
| jit_cold_prepare (µs) | 197.98 → 155.77 (-21.32%) | 203.65 → 162.02 (-20.44%) |
| profile_portable_load (µs) | 51.58 → 27.71 (-46.28%) | 50.79 → 26.69 (-47.46%) |
| profile_runtime_load (µs) | 52.08 → 27.56 (-47.08%) | 51.15 → 26.73 (-47.74%) |
| profile_portable_close (µs) | 2.62 → 2.79 (+6.36%) | 2.69 → 2.58 (-3.89%) |
| profile_runtime_close (µs) | 2.69 → 2.79 (+3.89%) | 2.75 → 2.58 (-6.04%) |
| callback_load (µs) | 124.88 → 94.29 (-24.49%) | 128.29 → 99.54 (-22.41%) |
| callback_close (µs) | 6.58 → 6.25 (-5.06%) | 6.83 → 6.98 (+2.12%) |
| jit_first_ffi (ns) | 4,813.00 → 5,041.50 (+4.75%) | 4,875.00 → 4,937.00 (+1.27%) |
| profile_portable_first (ns) | 2,458.00 → 2,604.50 (+5.96%) | 2,417.00 → 2,395.50 (-0.89%) |
| profile_runtime_first (ns) | 2,459.00 → 2,500.00 (+1.67%) | 2,459.00 → 2,333.00 (-5.12%) |
| callback_hot (ns) | 198.00 → 178.09 (-10.06%) | 192.44 → 195.31 (+1.49%) |
| aot_filter (µs) | 295.00 → 241.63 (-18.09%) | 295.23 → 236.54 (-19.88%) |
| jit_filter (µs) | 289.71 → 228.46 (-21.14%) | 286.88 → 225.00 (-21.57%) |
| jit_filter_sorted (µs) | 64.25 → 48.21 (-24.97%) | 66.50 → 45.33 (-31.83%) |
| jit_branch (µs) | 285.29 → 280.90 (-1.54%) | 282.67 → 276.79 (-2.08%) |
| jit_branch_sorted (µs) | 63.00 → 65.65 (+4.20%) | 64.06 → 63.54 (-0.81%) |

#### Candidate P50 / P95 / P99 on macos-arm64

| Runner | Metric | Clang C | Coffee AOT | Coffee JIT |
| --- | ---: | ---: | ---: | ---: |
| 1 | exec_to_main (µs) | 3,329.65 / 6,025.25 / 7,711.42 | 3,299.58 / 5,778.79 / 8,072.42 | 3,454.88 / 5,724.67 / 6,563.33 |
| 1 | cold_open (µs) | 178.67 / 507.96 / 680.12 | 189.40 / 543.67 / 1,023.04 | 364.04 / 908.92 / 1,031.17 |
| 1 | cold_resolve (ns) | 1,208.00 / 3,083.00 / 3,541.00 | 1,208.00 / 3,166.00 / 3,875.00 | 5,354.00 / 11,834.00 / 22,042.00 |
| 1 | first_ffi (ns) | 250.00 / 750.00 / 833.00 | 270.50 / 875.00 / 1,125.00 | 5,041.50 / 8,125.00 / 9,500.00 |
| 1 | open_to_result (µs) | 180.25 / 509.29 / 682.21 | 191.23 / 547.92 / 1,026.04 | 541.69 / 1,365.12 / 2,153.67 |
| 1 | exec_to_result (µs) | 3,515.77 / 6,455.21 / 8,230.79 | 3,510.50 / 6,205.00 / 8,432.83 | 4,012.38 / 6,828.08 / 8,633.17 |
| 1 | mix (ns) | 1.03 / 2.58 / 2.70 | 1.72 / 5.04 / 8.70 | 135.81 / 429.96 / 629.86 |
| 1 | filter (µs) | 211.54 / 333.96 / 391.04 | 241.63 / 360.29 / 463.21 | 228.46 / 358.62 / 469.92 |
| 1 | filter_sorted (µs) | 34.48 / 82.25 / 85.96 | 67.38 / 109.54 / 126.46 | 48.21 / 114.54 / 120.12 |
| 1 | branch (µs) | 141.15 / 277.42 / 313.08 | 282.02 / 464.67 / 680.75 | 280.90 / 425.79 / 450.67 |
| 1 | branch_sorted (µs) | 63.23 / 118.58 / 179.46 | 64.63 / 155.12 / 167.88 | 65.65 / 146.17 / 230.92 |
| 2 | exec_to_main (µs) | 3,664.79 / 7,110.62 / 9,488.50 | 3,318.79 / 6,339.08 / 12,793.75 | 3,266.10 / 6,378.67 / 13,344.00 |
| 2 | cold_open (µs) | 186.04 / 613.00 / 1,011.62 | 184.00 / 560.12 / 642.62 | 368.46 / 991.50 / 1,203.92 |
| 2 | cold_resolve (ns) | 1,229.50 / 3,416.00 / 4,833.00 | 1,208.00 / 3,250.00 / 4,041.00 | 5,354.50 / 11,625.00 / 36,625.00 |
| 2 | first_ffi (ns) | 292.00 / 875.00 / 1,125.00 | 291.00 / 916.00 / 1,083.00 | 4,937.00 / 8,083.00 / 9,375.00 |
| 2 | open_to_result (µs) | 187.29 / 617.42 / 1,015.00 | 185.62 / 563.79 / 646.00 | 551.23 / 1,365.29 / 2,120.71 |
| 2 | exec_to_result (µs) | 3,869.40 / 7,297.71 / 10,025.75 | 3,529.31 / 6,774.42 / 13,246.17 | 3,851.67 / 7,644.83 / 13,930.42 |
| 2 | mix (ns) | 1.05 / 2.74 / 2.89 | 1.72 / 5.19 / 5.45 | 133.95 / 457.68 / 604.48 |
| 2 | filter (µs) | 208.62 / 353.29 / 781.29 | 236.54 / 364.67 / 747.42 | 225.00 / 377.00 / 480.25 |
| 2 | filter_sorted (µs) | 34.04 / 81.79 / 93.38 | 66.73 / 110.25 / 180.96 | 45.33 / 113.12 / 119.54 |
| 2 | branch (µs) | 139.85 / 288.17 / 381.62 | 275.25 / 468.79 / 529.67 | 276.79 / 536.00 / 1,566.54 |
| 2 | branch_sorted (µs) | 62.69 / 110.54 / 173.83 | 63.19 / 155.58 / 216.21 | 63.54 / 142.83 / 400.17 |

#### Owner probe medians on macos-arm64

| Runner | Side | FD | Heap KiB | RSS KiB | Peak RSS KiB | User ms | System ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | previous | 3.0 | 326.4 → 921.6 → 921.7 → 921.7 | 2,416.0 → 4,000.0 → 4,000.0 → 4,000.0 | 4,048.0 | 303.7 | 18.9 |
| 1 | candidate | 3.0 | 326.4 → 632.2 → 634.4 → 779.1 | 2,400.0 → 3,184.0 → 3,192.0 → 3,584.0 | 3,632.0 | 239.9 | 17.2 |
| 2 | previous | 3.0 | 326.4 → 921.6 → 921.6 → 921.7 | 2,432.0 → 4,016.0 → 4,016.0 → 4,016.0 | 4,064.0 | 313.5 | 25.4 |
| 2 | candidate | 3.0 | 471.2 → 921.7 → 921.7 → 921.7 | 2,808.0 → 3,984.0 → 3,984.0 → 3,984.0 | 4,032.0 | 257.5 | 22.3 |

Snapshots follow 16 warmups, 128 timed cycles, then 512 and 1,024 additional short cycles. CPU is cumulative at the last snapshot. FD counts matched at all four stages.


### [macos-intel](https://github.com/nostalgiatan/coffee/actions/runs/52075413715)


#### P50 change on macos-intel

| Metric | Runner 1 | Runner 2 |
| --- | ---: | ---: |
| jit_exec_to_result (µs) | 8,784.77 → 7,112.93 (-19.03%) | 10,271.72 → 10,182.61 (-0.87%) |
| jit_open_to_result (µs) | 1,279.77 → 994.12 (-22.32%) | 1,470.20 → 1,322.51 (-10.05%) |
| jit_cold_prepare (µs) | 600.87 → 388.90 (-35.28%) | 661.53 → 479.05 (-27.58%) |
| profile_portable_load (µs) | 210.51 → 90.80 (-56.86%) | 192.52 → 107.27 (-44.28%) |
| profile_runtime_load (µs) | 204.47 → 89.99 (-55.99%) | 192.69 → 107.65 (-44.13%) |
| profile_portable_close (µs) | 13.50 → 9.85 (-27.04%) | 11.23 → 12.02 (+7.03%) |
| profile_runtime_close (µs) | 13.15 → 8.88 (-32.48%) | 11.54 → 11.97 (+3.72%) |
| callback_load (µs) | 317.21 → 265.16 (-16.41%) | 449.51 → 339.38 (-24.50%) |
| callback_close (µs) | 20.73 → 22.87 (+10.32%) | 29.33 → 26.77 (-8.73%) |
| jit_first_ffi (ns) | 6,517.50 → 5,886.00 (-9.69%) | 7,661.50 → 7,098.00 (-7.35%) |
| profile_portable_first (ns) | 6,987.00 → 5,173.00 (-25.96%) | 5,586.00 → 6,567.50 (+17.57%) |
| profile_runtime_first (ns) | 6,703.00 → 5,134.00 (-23.41%) | 5,501.50 → 6,740.00 (+22.51%) |
| callback_hot (ns) | 377.49 → 397.09 (+5.19%) | 536.29 → 516.36 (-3.72%) |
| aot_filter (µs) | 319.60 → 264.86 (-17.13%) | 361.81 → 304.58 (-15.82%) |
| jit_filter (µs) | 326.03 → 271.03 (-16.87%) | 377.66 → 316.04 (-16.32%) |
| jit_filter_sorted (µs) | 87.64 → 57.07 (-34.87%) | 120.14 → 92.92 (-22.66%) |
| jit_branch (µs) | 385.59 → 338.46 (-12.22%) | 446.19 → 378.43 (-15.19%) |
| jit_branch_sorted (µs) | 139.17 → 74.12 (-46.74%) | 181.88 → 118.73 (-34.72%) |

#### Candidate P50 / P95 / P99 on macos-intel

| Runner | Metric | Clang C | Coffee AOT | Coffee JIT |
| --- | ---: | ---: | ---: | ---: |
| 1 | exec_to_main (µs) | 6,133.45 / 9,669.64 / 10,129.74 | 6,227.62 / 10,004.37 / 10,509.17 | 6,027.77 / 9,974.09 / 10,481.76 |
| 1 | cold_open (µs) | 307.49 / 541.25 / 634.09 | 325.20 / 514.52 / 542.66 | 581.87 / 918.05 / 1,203.08 |
| 1 | cold_resolve (ns) | 1,661.00 / 2,454.00 / 2,968.00 | 1,646.00 / 2,462.00 / 2,834.00 | 10,801.50 / 15,713.00 / 26,829.00 |
| 1 | first_ffi (ns) | 304.00 / 484.00 / 665.00 | 306.00 / 461.00 / 697.00 | 5,886.00 / 8,734.00 / 10,805.00 |
| 1 | open_to_result (µs) | 309.31 / 544.05 / 636.93 | 327.09 / 516.95 / 546.44 | 994.12 / 1,541.56 / 1,885.56 |
| 1 | exec_to_result (µs) | 6,482.88 / 10,219.58 / 10,653.27 | 6,671.46 / 10,415.79 / 11,032.00 | 7,112.93 / 11,335.94 / 12,546.70 |
| 1 | mix (ns) | 1.71 / 3.12 / 3.57 | 2.33 / 4.28 / 5.11 | 350.85 / 545.74 / 573.11 |
| 1 | filter (µs) | 229.96 / 283.31 / 297.83 | 264.86 / 344.35 / 381.61 | 271.03 / 349.97 / 449.06 |
| 1 | filter_sorted (µs) | 28.50 / 45.25 / 77.07 | 61.38 / 115.15 / 148.79 | 57.07 / 109.46 / 149.54 |
| 1 | branch (µs) | 364.36 / 447.70 / 472.49 | 329.14 / 422.43 / 520.85 | 338.46 / 435.01 / 503.52 |
| 1 | branch_sorted (µs) | 64.47 / 115.81 / 138.21 | 77.59 / 129.19 / 143.88 | 74.12 / 134.78 / 151.99 |
| 2 | exec_to_main (µs) | 8,789.25 / 11,599.37 / 34,649.88 | 9,064.24 / 11,126.68 / 45,086.65 | 8,839.99 / 11,547.01 / 14,058.88 |
| 2 | cold_open (µs) | 442.76 / 649.32 / 4,494.09 | 447.37 / 683.22 / 984.24 | 824.16 / 1,230.20 / 4,153.53 |
| 2 | cold_resolve (ns) | 1,941.00 / 2,670.00 / 3,310.00 | 1,937.00 / 2,510.00 / 3,478.00 | 13,764.50 / 18,504.00 / 59,474.00 |
| 2 | first_ffi (ns) | 371.00 / 670.00 / 810.00 | 366.50 / 595.00 / 802.00 | 7,098.00 / 11,979.00 / 48,463.00 |
| 2 | open_to_result (µs) | 445.19 / 652.28 / 4,496.95 | 449.90 / 685.90 / 986.73 | 1,322.51 / 2,127.07 / 7,954.52 |
| 2 | exec_to_result (µs) | 9,235.30 / 12,125.91 / 39,171.42 | 9,518.91 / 11,808.29 / 46,310.33 | 10,182.61 / 13,049.21 / 22,943.71 |
| 2 | mix (ns) | 2.61 / 3.40 / 8.59 | 3.62 / 4.50 / 17.58 | 489.01 / 561.68 / 595.20 |
| 2 | filter (µs) | 252.06 / 312.61 / 395.29 | 304.58 / 360.60 / 451.15 | 316.04 / 386.82 / 433.42 |
| 2 | filter_sorted (µs) | 40.70 / 60.77 / 178.29 | 100.25 / 167.59 / 424.67 | 92.92 / 157.20 / 205.09 |
| 2 | branch (µs) | 399.21 / 472.65 / 578.54 | 372.58 / 457.68 / 552.47 | 378.43 / 487.64 / 556.69 |
| 2 | branch_sorted (µs) | 99.80 / 188.13 / 1,174.17 | 111.96 / 152.09 / 243.08 | 118.73 / 182.95 / 425.27 |

#### Owner probe medians on macos-intel

| Runner | Side | FD | Heap KiB | RSS KiB | Peak RSS KiB | User ms | System ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | previous | 3.0 | 39.1 → 56.9 → 57.6 → 59.1 | 1,504.0 → 1,766.0 → 1,892.0 → 2,130.0 | 2,166.0 | 608.7 | 49.8 |
| 1 | candidate | 3.0 | 38.4 → 56.1 → 57.6 → 59.1 | 1,364.0 → 1,604.0 → 1,828.0 → 2,052.0 | 2,064.0 | 555.8 | 43.3 |
| 2 | previous | 3.0 | 38.4 → 59.1 → 59.1 → 59.1 | 1,384.0 → 2,128.0 → 2,130.0 → 2,130.0 | 2,166.0 | 772.3 | 97.9 |
| 2 | candidate | 3.0 | 41.4 → 59.1 → 59.1 → 59.1 | 1,818.0 → 2,052.0 → 2,052.0 → 2,052.0 | 2,064.0 | 669.5 | 68.2 |

Snapshots follow 16 warmups, 128 timed cycles, then 512 and 1,024 additional short cycles. CPU is cumulative at the last snapshot. FD counts matched at all four stages.


### [windows-x64](https://github.com/nostalgiatan/coffee/actions/runs/52075413711)


#### P50 change on windows-x64

| Metric | Runner 1 | Runner 2 |
| --- | ---: | ---: |
| jit_exec_to_result (µs) | 6,080.15 → 6,076.90 (-0.05%) | 4,044.95 → 4,014.45 (-0.75%) |
| jit_open_to_result (µs) | 1,413.50 → 1,371.00 (-3.01%) | 1,041.90 → 1,003.90 (-3.65%) |
| jit_cold_prepare (µs) | 507.65 → 456.00 (-10.17%) | 377.90 → 340.30 (-9.95%) |
| profile_portable_load (µs) | 135.50 → 111.60 (-17.64%) | 107.60 → 82.85 (-23.00%) |
| profile_runtime_load (µs) | 133.45 → 120.00 (-10.08%) | 105.25 → 92.10 (-12.49%) |
| profile_portable_close (µs) | 5.45 → 6.35 (+16.51%) | 3.70 → 4.20 (+13.51%) |
| profile_runtime_close (µs) | 6.20 → 5.90 (-4.84%) | 4.20 → 3.90 (-7.14%) |
| load_ns (µs) | 402.10 → 361.20 (-10.17%) | 306.40 → 273.00 (-10.90%) |
| close_ns (µs) | 14.00 → 16.20 (+15.71%) | 9.60 → 11.90 (+23.96%) |
| dynamic_cycle (µs) | 1,388.55 → 1,331.25 (-4.13%) | 1,054.65 → 1,019.95 (-3.29%) |
| dynamic_teardown (µs) | 178.20 → 167.65 (-5.92%) | 160.55 → 154.50 (-3.77%) |
| jit_reload_open_to_result (µs) | 1,210.25 → 1,158.30 (-4.29%) | 890.50 → 862.60 (-3.13%) |
| jit_first_ffi (ns) | 6,100.00 → 3,400.00 (-44.26%) | 4,100.00 → 2,400.00 (-41.46%) |
| profile_portable_first (ns) | 700.00 → 600.00 (-14.29%) | 400.00 → 400.00 (+0.00%) |
| profile_runtime_first (ns) | 700.00 → 600.00 (-14.29%) | 400.00 → 300.00 (-25.00%) |
| jit_reload_first_ffi (ns) | 4,600.00 → 2,400.00 (-47.83%) | 3,600.00 → 1,800.00 (-50.00%) |
| jit_hot_call (ns) | 212.39 → 199.79 (-5.93%) | 157.39 → 156.87 (-0.33%) |
| aot_filter (µs) | 314.95 → 253.85 (-19.40%) | 273.50 → 229.85 (-15.96%) |
| jit_filter (µs) | 306.90 → 245.95 (-19.86%) | 271.25 → 216.90 (-20.04%) |
| jit_filter_sorted (µs) | 69.30 → 49.00 (-29.29%) | 60.80 → 43.20 (-28.95%) |
| jit_branch (µs) | 305.75 → 302.20 (-1.16%) | 281.25 → 268.00 (-4.71%) |
| jit_branch_sorted (µs) | 71.60 → 66.50 (-7.12%) | 61.60 → 57.20 (-7.14%) |

#### Candidate P50 / P95 / P99 on windows-x64

| Runner | Metric | Clang C | Coffee AOT | Coffee JIT |
| --- | ---: | ---: | ---: | ---: |
| 1 | exec_to_main (µs) | 4,696.10 / 5,867.60 / 6,110.10 | 4,673.45 / 5,602.50 / 6,156.50 | 4,702.50 / 5,543.00 / 5,761.30 |
| 1 | cold_open (µs) | 145.40 / 198.30 / 243.50 | 144.20 / 196.30 / 210.70 | 899.85 / 1,086.70 / 1,234.70 |
| 1 | cold_resolve (ns) | 3,100.00 / 5,500.00 / 5,900.00 | 3,050.00 / 5,400.00 / 6,200.00 | 1,800.00 / 2,300.00 / 3,300.00 |
| 1 | first_ffi (ns) | 1,400.00 / 2,800.00 / 3,300.00 | 1,300.00 / 2,600.00 / 3,200.00 | 3,400.00 / 5,100.00 / 6,700.00 |
| 1 | open_to_result (µs) | 149.75 / 204.40 / 250.40 | 148.45 / 204.30 / 218.50 | 1,371.00 / 1,668.50 / 1,846.30 |
| 1 | exec_to_result (µs) | 4,847.00 / 6,079.40 / 6,342.90 | 4,833.40 / 5,776.60 / 6,342.40 | 6,076.90 / 7,002.10 / 7,605.30 |
| 1 | mix (ns) | 1.86 / 1.93 / 3.05 | 4.91 / 5.54 / 9.62 | 198.45 / 211.47 / 244.51 |
| 1 | filter (µs) | 219.60 / 243.00 / 498.40 | 253.85 / 278.20 / 290.90 | 245.95 / 271.30 / 326.70 |
| 1 | filter_sorted (µs) | 24.20 / 28.90 / 45.30 | 60.80 / 76.30 / 107.90 | 49.00 / 62.00 / 78.50 |
| 1 | branch (µs) | 279.65 / 306.80 / 358.10 | 302.40 / 336.60 / 606.50 | 302.20 / 338.90 / 384.10 |
| 1 | branch_sorted (µs) | 36.90 / 50.30 / 62.80 | 65.90 / 83.70 / 93.90 | 66.50 / 87.90 / 240.40 |
| 2 | exec_to_main (µs) | 3,004.80 / 3,647.00 / 4,218.80 | 3,013.65 / 3,729.70 / 4,019.80 | 3,009.55 / 3,697.80 / 3,957.10 |
| 2 | cold_open (µs) | 106.35 / 129.70 / 140.80 | 106.70 / 140.20 / 154.50 | 653.95 / 768.20 / 867.40 |
| 2 | cold_resolve (ns) | 2,100.00 / 3,100.00 / 3,700.00 | 2,000.00 / 2,800.00 / 3,900.00 | 1,400.00 / 1,800.00 / 2,000.00 |
| 2 | first_ffi (ns) | 1,000.00 / 1,600.00 / 2,600.00 | 1,000.00 / 1,700.00 / 2,700.00 | 2,400.00 / 3,300.00 / 4,300.00 |
| 2 | open_to_result (µs) | 109.50 / 133.50 / 144.10 | 109.65 / 144.00 / 157.50 | 1,003.90 / 1,140.80 / 1,334.10 |
| 2 | exec_to_result (µs) | 3,118.90 / 3,772.90 / 4,358.80 | 3,120.55 / 3,862.60 / 4,164.00 | 4,014.45 / 4,729.80 / 5,292.10 |
| 2 | mix (ns) | 1.64 / 2.03 / 2.08 | 4.15 / 5.98 / 8.33 | 156.63 / 275.29 / 283.45 |
| 2 | filter (µs) | 195.90 / 215.00 / 255.70 | 229.85 / 271.10 / 289.60 | 216.90 / 250.00 / 266.60 |
| 2 | filter_sorted (µs) | 21.20 / 31.30 / 36.30 | 64.50 / 78.70 / 95.90 | 43.20 / 57.60 / 66.00 |
| 2 | branch (µs) | 260.85 / 288.70 / 325.10 | 261.65 / 300.10 / 308.00 | 268.00 / 302.20 / 326.00 |
| 2 | branch_sorted (µs) | 36.90 / 42.80 / 60.00 | 56.80 / 70.30 / 100.70 | 57.20 / 70.80 / 86.00 |

#### Windows reload probe medians

| Runner | Side | Handles before → after | Peak working set KiB | Private KiB | User ms | Kernel ms | QPC tick ns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | previous | 45.0 → 45.0 | 4,632.0 | 962.0 | 15.625 | 31.25 | 100.0 |
| 1 | candidate | 45.0 → 45.0 | 4,582.0 | 998.0 | 31.25 | 31.25 | 100.0 |
| 2 | previous | 45.0 → 45.0 | 4,636.0 | 966.0 | 23.4375 | 15.625 | 100.0 |
| 2 | candidate | 45.0 → 45.0 | 4,584.0 | 1,002.0 | 15.625 | 15.625 | 100.0 |

## Stability and interpretation

The [extended CI](https://github.com/nostalgiatan/coffee/actions/runs/52075431013)
checks strict seed equivalence and native targets. The Linux test job
reported 607 passing Coffee tests across the 14 stages, 100 additional
library and application tests and 22 Rust tests. It ran 128 HTTP waves
and 1,000 cycles each of unload, replacement, rollback and close. The
[unified JIT jobs](https://github.com/nostalgiatan/coffee/actions/runs/52075413716)
also exercise platform bindings.

* Both Windows probes ended 256 reloads and 8,192 registrations with the
  same live heap count as at the start. Every reload sample balanced its
  handle count. The native tests exercised DLL and worker paths with both
  locally generated and SHA-256 checked cross-built Windows images.
* Both Linux jobs observed 1,088 bytes of heap growth over 512 reloads on
  both revisions. The Rust probes check file descriptors and outstanding
  children. The macOS probe checks descriptors at four points and verifies
  no children remain. The counters describe finite workloads. Run longer
  tests with the intended host allocator before estimating long-term RSS.
  Apple Silicon runner 1 still showed a late rise in median live heap
  from 634.4 to 779.1 KiB. Runner 2 held at 921.7 KiB over both extended
  snapshots. The cause of the step changes remains unconfirmed.
* On Linux, 128-export module close still costs 15.89 and 6.36 µs more
  at P50 even though load plus close improved. Windows context close also
  rose 15.71% and 23.96%. Whole DLL teardown includes extra work. Time it
  separately from closing a context. No cleanup is deferred to hide cost.
* Linux random JIT scoring regressed by 2.93% and 7.10% in the combined
  module, versus +1.60% and +0.10% in isolation. The independent control
  also changes execution order. Layout and prediction still need profiling.
  The range filter improved on both runners, but Clang C kept a lower
  median. The pipeline currently treats Coffee's positive optimization
  levels alike. Assigning the same command-line level does not equalize
  the compilers' optimization pipelines.
* Intel Mac runner 2 shows why the tails matter. Runtime profile load
  fell from 192.69 to 107.65 µs at P50 while P99 rose from 430.56 to
  2,641.22 µs. Runner 1 improved at both percentiles. Windows runner 1
  also had a slower P99 for the whole reload cycle. Some TCP metrics have
  only ten batches, so P95 and P99 both select the maximum. Do not
  extrapolate service-level guarantees from these shared runners.
* In an embedding application, keep an owner alive across trusted batches,
  pin callback lifetimes through close and submit contiguous columns with
  explicit borrow scopes. Use the supervised or sandboxed entry point when
  required. Preserve deadlines and verify worker cleanup on error paths.
  A native process boundary by itself does not provide a sandbox.
