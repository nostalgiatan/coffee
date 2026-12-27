# Runtime follow-up against v0.13.0-dev1

This report records the first implementation of serial compaction.
The [workspace and FFI follow-up](dev2-workspace.md) revisits the
512-export first call, sparse prediction and concurrent traversal.

Both Linux runners loaded 128 and 512 exports faster. The Windows
runtime close probe also improved on both runners. Serial traversal
of 512 independent functions now takes 47 executable pages on all four
targets. The largest remaining variation is in small macOS workloads.

## Builds and controls

Each comparison builds [dev1](https://github.com/nostalgiatan/coffee/commit/62bea9b0232b7f66817975ff95d998b8f27cfd1d)
and one candidate together on each runner. The two jobs per platform
reverse the order of the demand probes. Compare within a row. Candidates
are cumulative and the runners differ between revisions.

| Candidate | Change | Actions |
| --- | --- | --- |
| [`8f6019e`](https://github.com/nostalgiatan/coffee/commit/8f6019e5dbb6fcc5632c18844f5e8febed745f78) | Bulk index and image lifetime | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52121441160) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52121441201) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52121441245) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52121441113) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52121471290) |
| [`86144e1`](https://github.com/nostalgiatan/coffee/commit/86144e1204ae80f9d59b50b842cd968298c53318) | Serial layout, packed tags and budgeted prediction | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52122513862) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52122513929) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52122513882) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52122513868) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52122535797) |
| [`9a5b10d`](https://github.com/nostalgiatan/coffee/commit/9a5b10dc812d3185b8147c896d20c91fb5ca6311) | Primary globals and validated relocation | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52123592867) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52123592859) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52123592892) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52123592822) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52124603434) |

The first candidate still took 12.0% and 17.5% longer to load 512
exports on Linux. The second stopped on the serial page test on both
Linux jobs before timing. Its six Windows and Mac runs are partial
evidence only. A disposable trace showed two global symbols preceding
the functions. The final candidate passed the same assertion on both
Linux jobs. The temporary workflow has been removed.

The [timing CSV](dev2-followup-timings.csv) contains P50, P95 and P99
in ns for both complete matrices. A means dev1, B means the candidate.
The [resource CSV](dev2-followup-resources.csv) covers the final candidate
and its matching control. See [how to merge the artifacts](managed-runtime.md)
and the [earlier measurements](dev2-runtime.md).

## Loading and shutdown

Linux can emit primary globals even for a scalar library. They prevented
bulk publication and shifted the export rows. The loader now checks that
the registry contains only a dense prefix of this generation, preserves
those entries and builds both name tables in one pass. Imports, collisions
and unrelated entries still use normal first-definition lookup. The
snapshot checksum includes every byte required by CFL2. Target and body
checks remain in place.

Arity, result type and access mode now fit in one byte per export, down
from three 64-bit integers. Zero rejects data and unsupported signatures.
An implicit row offset saves another eight bytes per root for a fresh
directory. At 100,000 entries these two changes account for about
2.96 MiB of array payload. Other memory changes depend on the allocator.

On Windows the isolation snapshot and its list node now share one
allocation. Closed code images can omit a spare writable page when they
have no writable state. The timings measure these changes together.

Final medians in µs, 100 samples per side. The 128 and 512 columns
measure load alone. The last column includes the first call.

| Runner | 128 exports | 512 exports | 2,048 exports through first result |
| --- | --- | --- | --- |
| Linux 1 | 121.54 → 85.56 (-29.6%) | 410.48 → 307.46 (-25.1%) | 1694.59 → 1260.17 (-25.6%) |
| Linux 2 | 135.31 → 101.54 (-25.0%) | 502.98 → 382.22 (-24.0%) | 2416.5 → 1584.69 (-34.4%) |
| Mac Arm 1 | 132.9 → 84.35 (-36.5%) | 443.04 → 305.73 (-31.0%) | 2039.81 → 1417.54 (-30.5%) |
| Mac Arm 2 | 121.42 → 81.69 (-32.7%) | 420.33 → 314.12 (-25.3%) | 2000.12 → 1270.27 (-36.5%) |
| Mac Intel 1 | 449.76 → 224.71 (-50.0%) | 1166.26 → 748.57 (-35.8%) | 4487.46 → 3008.7 (-33.0%) |
| Mac Intel 2 | 318.4 → 197.44 (-38.0%) | 1015.16 → 599.62 (-40.9%) | 3045.08 → 2846.19 (-6.5%) |
| Windows 1 | 123.5 → 86.4 (-30.0%) | 703.4 → 417.45 (-40.7%) | 1926.45 → 1436.6 (-25.4%) |
| Windows 2 | 167.4 → 111.1 (-33.6%) | 853.65 → 537.75 (-37.0%) | 2440.8 → 1790.2 (-26.7%) |

The Linux rows below measure load. Windows measures `profile_runtime_close`
in the paired runtime probe. Full traversal and shutdown after background
work are different workloads.

| Runner | Probe | Samples per side | dev1 P50 / P95 / P99 (µs) | Final P50 / P95 / P99 (µs) | Δ P50 |
| --- | --- | --- | --- | --- | --- |
| Linux 1 | 128 | 100 | 121.54 / 137.28 / 147.78 | 85.56 / 102.38 / 107.91 | -29.6% |
| Linux 1 | 512 | 100 | 410.48 / 476.31 / 484.62 | 307.46 / 384.92 / 432.48 | -25.1% |
| Linux 2 | 128 | 100 | 135.31 / 151.82 / 156.89 | 101.54 / 112.64 / 127.33 | -25.0% |
| Linux 2 | 512 | 100 | 502.98 / 635.47 / 642.49 | 382.22 / 413.11 / 417.50 | -24.0% |
| Windows 1 | runtime close | 160 | 4.90 / 8.50 / 11.00 | 3.50 / 6.70 / 8.40 | -28.6% |
| Windows 2 | runtime close | 160 | 7.30 / 11.60 / 22.10 | 5.40 / 10.00 / 18.80 | -26.0% |

The Linux diagnostic repeated each width in six additional pairs of
fresh processes per runner on a fixed CPU, alternating order and using
one identical image per width. All 24 pairs improved load. The medians
of the six paired CPU deltas for the whole probe were −18.0% and −18.1%
at 128 exports, −31.3% and −37.7% at 512. At 512 the minor fault counts
fell by 60% and 93%. Neither side recorded a major fault.

## Code layout and call history

After the first 16 roots, a full reservation of up to 16 eligible
leaves can move to one freshly sealed page. The runtime validates each
root, module row and registry symbol separately. A live scope prevents
movement. Bindings continue to use their generation and row. See
[entry-driven compilation](managed-runtime.md#entry-driven-compilation)
for the ownership checks and fallback.

All 32 serial traversals ended at 47 pages versus 512 for dev1. With
eight readers, the final footprint ranged from 47 to 212 pages. At
100,000 serial roots the RX counter fell from 100,000 to 6,265 runtime
pages (−93.7%). That is 390.63 → 24.47 MiB on Linux and Windows,
1,562.50 → 97.89 MiB on macOS with Coffee's 16 KiB layout. This counter
includes padding and excludes writable storage. It does not measure RSS.
Each 100,000-root case is one observation per job. Close time fell
66–96% across the eight jobs. Traversal through the final result improved
on seven jobs and took 2.3% longer on the second Intel Mac.

Each history trial starts with a fresh owner, three foreground misses
near the middle of a 512-entry image and a grant of four units. The
probe waits for that work before timing the next four calls. Across
eight jobs and ten trials per step, dev1 hit 0 of 320 calls for each
pattern. The candidate hit 320 of 320 forward, 320 of 320 backward
and 80 of 320 at stride three. A noncontiguous pattern predicts only
one root. These hits describe the controlled sequence after warmup.
They do not measure end-to-end latency or predict hit rates for an
arbitrary application. Hosts can keep the zero default for sparse
traffic and grant a small cumulative budget after observing a scan.

## Resource checks and limits

After 512 fresh owners the Linux jobs recorded unchanged descriptor and
thread counts, no child at the sampling boundaries, and RSS changes of
+288 and +280 KiB. glibc used heap rose by 7,984 and 8,832 bytes,
including allocator caches. Mac descriptor counts and Windows handle
counts ended unchanged. Windows private bytes increased by 308 and
528 KiB. The probes sample the whole process after close.

A separate local Windows run used 2,048 randomized cycles with 129
exports and checked calls around page boundaries. Handles stayed at
148 across 17 samples. RSS ended 32 KiB higher and private bytes
284 KiB lower. In six alternating measurements after warmup, loading
100,000 exports and calling one took 183.80 → 125.97 ms at P50. Median
private memory growth at that point was 103.85 → 88.26 MiB. These
short runs cannot establish long-term leak freedom.

The 512-export cycle exposes a tradeoff. Even though load and the full
cycle improved, the time from return of load to the first result rose
36.8% and 50.4% on Linux, 36.5% and 48.7% on Windows. Linux close in
that same workload rose 32.9% and 59.1%. In the separate fresh-process
Linux pairs the first-call and close medians at 512 both fell on each
runner. The standalone Windows runtime close probe above measures a
different image.

Six fresh local Windows processes per side reproduced the 512-export
first-call change (median of medians 77.0 → 107.1 µs), while the full
cycle fell from 908.0 to 632.9 µs. A separate process fault probe found
4–7 faults during that first call in dev1 and 26–28 in the candidate,
with fewer faults during load. In a shared process alternating the two
libraries, first call took 48.3 → 44.8 µs. Allocation history is a
possible contributor. These observations do not establish a cause.

The first Arm Mac took 90.0% longer for a one-export cycle and 48.7%
longer for 32. The second improved 15.3% and 17.4%. On the first runner
the ten-call block medians for one export ranged from 30 to 92 µs in
the candidate and 36 to 118 µs in dev1. All samples are included.
One Arm Mac also took 55.2% longer in the single 100,000-export load
observation. Time to full readiness at 2,048 exports increased 12.7%
on one Arm Mac and 20.6% on one Intel Mac. These cases need a more
stable host and interleaved repetitions before attribution.
