# JIT first calls, checked FFI and executable memory

See the [next comparison](dev2-tails.md) for the 512-function tail,
zero-argument FFI and out-of-order code layout.

The [previous run](dev2-followup.md) found a penalty on the first call
after loading a 512-function module. Separate the time spent loading,
compiling the first function and closing the owner when investigating it.
All comparisons below use [v0.13.0-dev1](https://github.com/nostalgiatan/coffee/commit/62bea9b0232b7f66817975ff95d998b8f27cfd1d)
as A. Each B includes the preceding changes. Each platform ran two
independent jobs per revision. Compare A and B within a job. Different
revisions can land on different hardware.

[Timing distributions](dev2-workspace-timings.csv) give nanoseconds
and relative changes at P50, P95 and P99. [Resource samples](dev2-workspace-resources.csv)
cover the final pair on each runner. A blank field means the operating
system probe did not provide the measurement. All inputs are generated
by the [public suite](../../coffee/jit/tools/perf/README.md).

| Revision | Change | Actions |
| --- | --- | --- |
| [`1dd33f1`](https://github.com/nostalgiatan/coffee/commit/1dd33f1daefc0afc310e9413191c04add4694171) | Unit workspace and scratch | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52129759437) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52129759412) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52129759362) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52129759442) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52129776866) |
| [`a412066`](https://github.com/nostalgiatan/coffee/commit/a412066758b849240496ba70590ac59c67eb6c24) | Checked integer FFI, prediction and packing | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52130238242) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52130238201) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52130238237) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52130238223) |
| [`a341943`](https://github.com/nostalgiatan/coffee/commit/a3419437365db81e68d780d791523f6482bf923c) | Additive batch loop | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52131035770) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52131035779) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52131035791) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52131035796) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52132451601) |

## Where the time went

The unit compiler already starts from checked IR. It used to allocate
front-end scratch including a 4,096-bucket lexical table. It also
materialized page padding for short functions. In disposable Windows
builds we timed these phases and counted process page faults. Each value
below is the median of six process medians with 100 samples per process.
The probes add overhead. They compare the previous dev2 build (`9a5b10d`)
with `a412066`, independently of the dev1 comparisons below.

| Phase | Time in µs | Page faults |
| --- | --- | --- |
| Construct workspace | 65.18 → 22.45 | 15.5 → 0 |
| Build temporary image | 21.35 → 1.50 | 8 → 0 |

[Unit workspaces](../../coffee/jit/src/unit_workspace.cf) now initialize
only the compiler capacity needed for verified IR. Each compilation owns
its mutable generator. The registry can reuse the short selection buffer
under its lock. For indexed modules with up to 128 KiB of name storage
the loader keeps a compact view and releases the original scratch before
the first call. Larger tables keep the original owner to bound copying.
Closed text without relocations can omit padding in the temporary buffer.
The executable mapping keeps its original alignment. Cached units,
relocations and data still use the normal image builder.

### 512 exports, µs

Each sample creates an owner, loads the same image, checks one named
call and closes the owner. After a warm-up the harness measures 100 new
owners per side. First call excludes load. The cycle includes creation,
load, execution and close. The harness times the whole cycle directly.
The two tail columns describe only the first call.

| Job | Load P50 | First P50 | First P95 | First P99 | Cycle P50 |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 625.7 → 533.8 (-14.7%) | 60.3 → 56.6 (-6.1%) | 73.6 → 88.5 (+20.2%) | 78.1 → 99.7 (+27.8%) | 739.1 → 653.9 (-11.5%) |
| Linux x64 2 | 626.2 → 542.6 (-13.3%) | 61.4 → 56.5 (-8.1%) | 71.4 → 62.7 (-12.1%) | 77.2 → 80.6 (+4.4%) | 746.5 → 661.0 (-11.5%) |
| Windows x64 1 | 632.9 → 532.5 (-15.9%) | 59.6 → 48.8 (-18.2%) | 78.4 → 74.2 (-5.4%) | 118.9 → 84.8 (-28.7%) | 786.5 → 623.3 (-20.8%) |
| Windows x64 2 | 860.5 → 548.8 (-36.2%) | 72.7 → 46.7 (-35.8%) | 87.4 → 55.3 (-36.7%) | 112.0 → 58.4 (-47.9%) | 1002.2 → 633.6 (-36.8%) |
| macOS arm64 1 | 456.8 → 319.9 (-30.0%) | 35.4 → 24.9 (-29.6%) | 67.3 → 41.7 (-38.1%) | 116.5 → 50.5 (-56.7%) | 507.4 → 353.0 (-30.4%) |
| macOS arm64 2 | 467.6 → 310.8 (-33.5%) | 34.0 → 24.7 (-27.3%) | 165.8 → 46.5 (-72.0%) | 244.8 → 87.5 (-64.2%) | 512.6 → 339.9 (-33.7%) |
| macOS x64 1 | 1049.4 → 763.6 (-27.2%) | 156.8 → 128.9 (-17.8%) | 187.8 → 159.7 (-15.0%) | 193.3 → 187.0 (-3.3%) | 1293.9 → 937.6 (-27.5%) |
| macOS x64 2 | 1216.7 → 908.5 (-25.3%) | 191.1 → 169.1 (-11.5%) | 226.6 → 278.8 (+23.1%) | 299.7 → 323.0 (+7.8%) | 1506.9 → 1153.1 (-23.5%) |

Across all eight jobs, the final median first call took 6.1% to 35.8%
less time. The time from owner creation to the first result fell at
both P50 and P99. The first column below compares the workspace revision
to its own dev1 build. The remaining columns use the final revision and
its matched dev1. The 2,048-export probe uses a separate owner and
includes load.

| Job | Workspace revision first P50 (µs) | Open to first P50 (µs) | Open to first P99 (µs) | Final close P50 (µs) | Final 2,048 load to first P50 (µs) |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 47.3 → 42.8 (-9.4%) | 691.9 → 597.5 (-13.6%) | 835.4 → 631.5 (-24.4%) | 47.4 → 55.6 (+17.4%) | 2512.2 → 1880.7 (-25.1%) |
| Linux x64 2 | 33.7 → 31.6 (-6.2%) | 692.3 → 602.6 (-13.0%) | 845.9 → 686.1 (-18.9%) | 49.6 → 58.0 (+17.0%) | 2909.9 → 1882.6 (-35.3%) |
| Windows x64 1 | 57.5 → 24.4 (-57.5%) | 729.5 → 581.1 (-20.3%) | 1039.8 → 698.9 (-32.8%) | 38.6 → 47.5 (+22.9%) | 2575.2 → 1772.3 (-31.2%) |
| Windows x64 2 | 36.1 → 22.6 (-37.4%) | 938.5 → 597.1 (-36.4%) | 1071.3 → 672.4 (-37.2%) | 69.4 → 34.4 (-50.4%) | 2926.4 → 1775.3 (-39.3%) |
| macOS arm64 1 | 30.5 → 27.7 (-9.2%) | 494.9 → 348.2 (-29.6%) | 926.3 → 553.2 (-40.3%) | 12.3 → 4.6 (-62.5%) | 2055.9 → 1327.1 (-35.4%) |
| macOS arm64 2 | 42.8 → 25.8 (-39.7%) | 502.5 → 335.3 (-33.3%) | 1697.0 → 562.4 (-66.9%) | 11.2 → 4.8 (-57.6%) | 2282.7 → 1428.2 (-37.4%) |
| macOS x64 1 | 144.7 → 64.6 (-55.3%) | 1226.2 → 899.3 (-26.7%) | 1454.2 → 1284.6 (-11.7%) | 69.4 → 38.8 (-44.0%) | 4309.0 → 3018.2 (-30.0%) |
| macOS x64 2 | 132.8 → 153.8 (+15.8%) | 1415.8 → 1104.1 (-22.0%) | 1914.1 → 1492.7 (-22.0%) | 80.9 → 47.7 (-41.0%) | 4786.5 → 3230.8 (-32.5%) |

## Checked calls

For a single generation, the checked integer path keeps the pin state
in locals. It validates the owner, module, signature and generation
under the lock and releases the pin after return. A retry resolves
the live entry again. Linked graphs and floating-point calls keep the
general pin. Bound calls still check the live slot. A scope keeps the
entry pinned throughout the host callback.

The [FFI probe](../../coffee/jit/tools/perf/scope.c) checks the result
of the same function on both sides. Each value is the median cost per
row in ns over 100 blocks of 4,096 calls or rows. Setup and binding are
outside the measured loop. Both scoped variants include
one acquisition and release per block. One uses scalar dispatch, the
other submits the whole column.
The second revision introduced the paired probe. On Linux it exposed
a slower batch path for a single input plus a constant. The final
revision handles that case once per batch, processes eight rows per
SIMD block and preserves wrapping addition and the scalar tail.

| Job | Named | Bound | Scope | Batch at a412066 | Final batch |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 137.73 → 113.69 (-17.5%) | 99.57 → 87.28 (-12.3%) | 8.39 → 8.40 (+0.1%) | 0.325 → 0.597 (+83.7%) | 0.372 → 0.230 (-38.2%) |
| Linux x64 2 | 137.52 → 113.18 (-17.7%) | 99.22 → 87.09 (-12.2%) | 8.39 → 8.40 (+0.1%) | 0.329 → 0.599 (+82.1%) | 0.374 → 0.228 (-39.0%) |
| Windows x64 1 | 207.48 → 123.95 (-40.3%) | 178.09 → 98.49 (-44.7%) | 11.55 → 11.44 (-1.0%) | 0.391 → 0.391 (+0.0%) | 0.366 → 0.293 (-19.9%) |
| Windows x64 2 | 199.45 → 133.22 (-33.2%) | 154.44 → 104.81 (-32.1%) | 11.52 → 11.28 (-2.1%) | 0.244 → 0.244 (+0.0%) | 0.317 → 0.293 (-7.6%) |
| macOS arm64 1 | 133.06 → 108.28 (-18.6%) | 92.90 → 70.31 (-24.3%) | 6.84 → 6.84 (+0.0%) | 0.244 → 0.244 (+0.0%) | 0.244 → 0.244 (+0.0%) |
| macOS arm64 2 | 125.49 → 107.30 (-14.5%) | 89.84 → 70.92 (-21.1%) | 6.71 → 6.84 (+1.8%) | 0.244 → 0.244 (+0.0%) | 0.244 → 0.244 (+0.0%) |
| macOS x64 1 | 497.56 → 380.74 (-23.5%) | 389.04 → 278.20 (-28.5%) | 46.14 → 47.24 (+2.4%) | 0.977 → 0.977 (+0.0%) | 0.977 → 0.977 (+0.0%) |
| macOS x64 2 | 557.01 → 252.69 (-54.6%) | 443.85 → 182.13 (-59.0%) | 48.58 → 36.26 (-25.4%) | 0.732 → 0.488 (-33.3%) | 1.221 → 0.732 (-40.0%) |

## Predictions and page ownership

Three foreground misses at an equal signed interval train the predictor.
A non-unit step can guide up to eight individual compilations. Each
checks budget and foreground work again. The default budget is zero.
This experiment explicitly grants four roots and waits until they
finish. The table counts ready calls out of 320 and the median time in
µs for the next four calls across 80 trials. Waiting and background CPU
are outside that interval. It measures accuracy on regular sequences.
It cannot establish a startup gain for unpredictable workloads.

| Step | Ready calls A → B | Next four P50 A → B (µs) |
| --- | --- | --- |
| 1 | 0 → 320 | 250.03 → 18.15 |
| -1 | 0 → 320 | 245.13 → 17.21 |
| 3 | 0 → 320 | 255.37 → 22.34 |

A small independent group can share a sealed page while keeping the
entry offsets for all its functions. Movement requires a fresh writable
page, complete validation and a successful seal before replacing the
registry entries. Live pins can delay or prevent a move. The following
ranges count executable pages after visiting all 512 exports. Each
platform contributes two jobs with three adjacent traversals and one
permutation per job. The permutation visits `(i * 129) % 512`. The
time column includes scheduling eight callers across all four orders.

| Platform | Page bytes | A 8 readers adjacent | B serial adjacent | B 8 adjacent | B 8 permuted | 8 readers P50 (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Linux x64 | 4096 | 512 | 47 | 16–19 | 47 | 54.36 → 23.84 |
| Windows x64 | 4096 | 512 | 47 | 16–17 | 47 | 81.12 → 30.18 |
| macOS arm64 | 16384 | 512 | 47 | 18–51 | 62–107 | 32.21 → 16.37 |
| macOS x64 | 16384 | 512 | 47 | 23–52 | 152–182 | 104.92 → 75.73 |

## Resource checks

For 512 repetitions after warm-up, each owner loads an image, calls one
export and closes. Process CPU includes the harness and its periodic
garbage collection. Values in the memory columns are end minus start
in KiB, including allocator retention. macOS provides peak RSS here.
The last column counts the change in file descriptors or Windows handles.

| Job | CPU (ms) | RSS | Peak RSS | Linux heap | Windows private | FD or handle count |
| --- | --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 350.1 → 309.7 | 352.0 → 112.0 | 156.0 → 0.0 | 8.0 → 7.6 | — | 0 → 0 |
| Linux x64 2 | 397.8 → 303.7 | -8.0 → 112.0 | 0.0 → 56.0 | 7.5 → 7.6 | — | 0 → 0 |
| Windows x64 1 | 375.0 → 250.0 | -248.0 → 508.0 | 0.0 → 0.0 | — | 16.0 → 628.0 | 0 → 0 |
| Windows x64 2 | 375.0 → 281.2 | -16.0 → 48.0 | 4.0 → 0.0 | — | 36.0 → -12.0 | 0 → 0 |
| macOS arm64 1 | 358.9 → 231.8 | — | 0.0 → 0.0 | — | — | 0 → 0 |
| macOS arm64 2 | 431.9 → 246.8 | — | 0.0 → 0.0 | — | — | 0 → 0 |
| macOS x64 1 | 758.8 → 545.9 | — | 0.0 → 0.0 | — | — | 0 → 0 |
| macOS x64 2 | 846.9 → 532.9 | — | 0.0 → 0.0 | — | — | 0 → 0 |

In a separate Windows run, 2,048 cycles visited between 16 and 129
distinct exports, alternately using explicit unload and direct close.
Handles stayed at 148, RSS rose 40 KiB and private bytes rose 72 KiB.
A separate 100,000-export load and first call across six measurements per
side took 182.09 → 125.39 ms at the median. Median additional working
set was 96.89 → 86.54 MiB and private allocation was 102.64 → 88.22 MiB.
These local observations cover a finite run. They cannot rule out a
slow leak.

## Regressions and limits

* On Linux the isolated first call at P99 rose 27.8% and 4.4%.
  The first job had ten candidate calls above 80 µs versus one for
  dev1. Close took another 8.2 and 8.4 µs at P50, about 17% on both
  jobs. In the separate Linux churn probe the six fresh-process
  pairs instead showed median close around 20 µs versus 40 µs for
  dev1. Allocation history is a variable to control in further traces.
* The zero-argument Linux scope and batch paths cost about 1.3 and
  0.6 ns more per row at P50. The single-input additive batch win
  does not extend to every signature. In particular the general
  factor-seven column and the additive batch have different kernels.
* One Intel Mac job recorded a P99 of 1,454 µs versus 214 µs for the
  first call in the separate `exports-512` test. The second job saw
  a 71% drop. The same first job recorded a 180% increase in the
  one-export cycle. Reproduce on a controlled host before depending
  on these tails. A 100-sample P99 depends on very few observations.
* The stride probe predicts a constant interval. Concurrent packing
  depends on the order in which work arrives and on outstanding pins.
  Page counts are measurements of these access patterns.

## Verification

The [final CI run](https://github.com/nostalgiatan/coffee/actions/runs/52132451601)
passed all ten jobs. The Linux build compared the self-hosted compiler
and AArch64 seed byte for byte. Local Windows stress covered 128 owners
with eight concurrent callers and changing budgets, 160 replacements
inside callbacks per side and 100 overlapping scope pairs during page
compaction. The report checks rejected 16 synthetic invalid inputs.
Only unassigned macOS jobs were retried after runner capacity failures.

## Reproduction

Collect the two Linux, two Windows and four macOS runtime artifacts
for one SHA into a directory, keeping the artifact directory names.
Run the following from the repository root with the matching candidate.
The first revision collected only candidate-side scope data, so the
paired FFI distributions start at the second revision.

```sh
python3 -B coffee/jit/tools/perf/report.py artifacts merged \
  62bea9b0232b7f66817975ff95d998b8f27cfd1d \
  a3419437365db81e68d780d791523f6482bf923c
```

Check the two jobs separately. The probes use generated modules and
small pure functions. Real callback graphs, cache-enabled code, data
relocations and mixed workloads can follow different paths. Keep the
default speculation budget until a trace shows that compiling ahead
saves foreground work.
