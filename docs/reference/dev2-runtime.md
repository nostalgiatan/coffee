# Runtime measurements for dev2 development

These first four rounds predate serial page compaction. See the
[follow-up measurements](dev2-followup.md) for the current layout,
Linux primary symbols and history-guided prefetch.

With 2,048 exports, the median time from load to the first result fell
on both Windows hosts and all four macOS hosts. The two Linux hosts
disagreed. After calling 100,000 independent roots, all eight jobs spent
less time in close. The serial case still uses a page per root.

All four revisions compare against [v0.13.0-dev1](https://github.com/nostalgiatan/coffee/commit/62bea9b0232b7f66817975ff95d998b8f27cfd1d).
Read each runner against its own baseline. The changes are cumulative.
A difference between two rows on different hosts cannot isolate the
effect of one patch.

| Revision | Change | Actions |
| --- | --- | --- |
| [`e5c10ae`](https://github.com/nostalgiatan/coffee/commit/e5c10ae19d6fa330ca37010f9684df0be5947f5d) | Compact directory plan, export index and short lifecycle probes | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52108977669) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52108977703) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52108977677) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52108977647) |
| [`ffb8218`](https://github.com/nostalgiatan/coffee/commit/ffb82182a4bd0bebeeb1faa98fa0694ec5b49504) | Demand groups, page reservations and eager image trimming | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52109590747) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52109590848) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52109590829) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52109590782) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52109612990) |
| [`49fcdba`](https://github.com/nostalgiatan/coffee/commit/49fcdbac1a93d37f9ff018ffb6cd71cdd1095f42) | Reader cleanup and a vector dispatch experiment | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52110813264) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52110813276) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52110813398) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52110813330) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52110827038) |
| [`8d5a98f`](https://github.com/nostalgiatan/coffee/commit/8d5a98fa83f4aee61fe73d8c79a0f172e7363826) | SSE2 blocks on x86, retained NEON shifts on Arm | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52111533552) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52111533580) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52111533545) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52111533575) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52111545562) |

## What changed

The old indexed loader allocated linked lists even for independent
exports. The directory now gives the root directly. Closures use a bit
per function when the module has call edges. Independent modules skip
four arrays of 64-bit integers, about 3.05 MiB at 100,000 roots. An empty
registry can build its own name table from the checked directory and
reader-computed hashes. A populated registry still resolves existing
names first. The reader drops its hash chains after installing the index
and keeps the spellings and offsets for decoding individual bodies.
Checksums, target validation and per-body checks still run.

Small eager loads reuse temporary storage for names and diagnostics.
The runtime can omit an unused read-only sentinel when no data or
relocation requires it. The [scheduler and page lifetime](managed-runtime.md#entry-driven-compilation)
depend on the requests already queued and the number of ready entries.
Neither optimization needs a background budget.

## Reading the measurements

The [timing CSV](dev2-timings.csv) records nanoseconds for selected
metrics on all four revisions. A is dev1 and B is the listed commit.
The suffixes 50, 95 and 99 stand for the median, P95 and P99.
Negative percentages mean less elapsed time. Each short cycle and
load-to-first distribution has 100 samples after warmup. Short cycles
include owner creation, the optional host registration, image load, one
checked call and immediate close. The image and library are already
in memory. The callback fixture includes a Python trampoline.

The [public suite](../../coffee/jit/tools/perf/README.md) runs ten
alternating pairs for its paired metrics. The first revision always
runs the separate demand probes on A first. From the second revision
onward, runner 2 starts those probes on B. For each platform the two
jobs use separate environments. The 100,000-entry sparse cells have
one observation per job. They cannot support percentile estimates.

## Final candidate against dev1

Each cell lists dev1 → `8d5a98f` and the time change.

| Target and run | One export, full cycle P50 (µs) | Seven with callback, full cycle P50 (µs) | 2,048 exports, load through first result P50 (ms) | 100,000 called, close (ms) |
| --- | ---: | ---: | ---: | ---: |
| linux-x86_64 1 | 87.57 → 87.26 (-0.3%) | 137.02 → 136.97 (-0.036%) | 2.50 → 2.42 (-3.4%) | 36.81 → 32.01 (-13.0%) |
| linux-x86_64 2 | 45.73 → 42.65 (-6.7%) | 77.48 → 76.21 (-1.6%) | 1.65 → 1.68 (+1.9%) | 16.25 → 12.25 (-24.6%) |
| macos-aarch64 1 | 103.29 → 37.56 (-63.6%) | 80.75 → 187.75 (+132.5%) | 1.95 → 1.62 (-17.2%) | 236.74 → 67.92 (-71.3%) |
| macos-aarch64 2 | 42.81 → 32.52 (-24.0%) | 79.33 → 65.88 (-17.0%) | 1.75 → 1.52 (-13.2%) | 265.36 → 88.54 (-66.6%) |
| macos-x86_64 1 | 166.84 → 146.07 (-12.4%) | 268.83 → 262.42 (-2.4%) | 3.45 → 2.89 (-16.3%) | 418.77 → 40.95 (-90.2%) |
| macos-x86_64 2 | 206.44 → 169.97 (-17.7%) | 349.42 → 196.34 (-43.8%) | 4.59 → 3.54 (-22.8%) | 428.41 → 157.81 (-63.2%) |
| windows-x86_64 1 | 68.25 → 63.50 (-7.0%) | 122.95 → 119.90 (-2.5%) | 2.79 → 1.78 (-36.1%) | 194.81 → 39.51 (-79.7%) |
| windows-x86_64 2 | 65.55 → 62.80 (-4.2%) | 119.50 → 117.05 (-2.1%) | 2.89 → 2.01 (-30.5%) | 193.52 → 39.80 (-79.4%) |

| Target and run | 100,000 exports, load through first result (ms) | 100,000 exports, start through last result (ms) | 512 roots, RX pages with eight readers |
| --- | ---: | ---: | ---: |
| linux-x86_64 1 | 163.49 → 165.88 (+1.5%) | 5613.31 → 4867.59 (-13.3%) | 512 → 155–159 |
| linux-x86_64 2 | 121.20 → 120.14 (-0.9%) | 2910.53 → 2808.81 (-3.5%) | 512 → 148–155 |
| macos-aarch64 1 | 132.32 → 160.72 (+21.5%) | 6051.94 → 5930.23 (-2.0%) | 512 → 160–210 |
| macos-aarch64 2 | 98.29 → 99.20 (+0.9%) | 4154.66 → 3943.78 (-5.1%) | 512 → 157–192 |
| macos-x86_64 1 | 500.34 → 174.40 (-65.1%) | 14497.53 → 11323.95 (-21.9%) | 512 → 173–187 |
| macos-x86_64 2 | 284.59 → 875.72 (+207.7%) | 15675.34 → 14413.30 (-8.1%) | 512 → 175–223 |
| windows-x86_64 1 | 134.80 → 103.79 (-23.0%) | 4894.45 → 4279.40 (-12.6%) | 512 → 147–149 |
| windows-x86_64 2 | 131.74 → 104.41 (-20.7%) | 4487.95 → 4305.22 (-4.1%) | 512 → 148–155 |

## Limits and regressions

* P99 for 2,048 exports improved in seven of eight comparisons. Apple
  Silicon run 1 went from 5.016 to 7.097 ms, while run 2 went from 2.489
  to 1.785 ms. The 100,000-export single-call measurements on Intel macOS
  moved in opposite directions, from 500 to 174 ms and 285 to 876 ms.
  Repeat that case before relying on the sparse startup numbers.
* In the third revision, Linux Rust map P50 rose by 22.33% and 20.09%
  against dev1. The final revision removes the AVX2 dispatch and loads
  eight rows per SSE2 block before storing. The same Rust probe changed
  by −0.03% and −12.53%. The preallocated factor-8 test on Linux changed
  by +0.1% and +3.6%. Keep the probes separate. Rust allocates the output
  and looks up a name, while the column probe reuses storage and a binding.
* On Apple Silicon the NEON power-of-two shift reduced factor-8 P50
  from 24.31 to 14.48 µs and from 27.42 to 14.35 µs. Multiplication by
  seven takes a different path. It changed little on one host and slowed
  on the other. The general multiply and overlapping cases still have
  their own checks.
* Linux 128- and 512-export short cycles slowed on both final runners.
  At 512, load P50 rose from 611 to 697 µs and 411 to 481 µs. The first
  call changed by at most 2 µs at the displayed precision and close
  took 13 and 9 µs longer. These cycles touch one root, below the pool
  threshold. The Linux dynamic cycle also rose by 2.15% and 0.97%.
  Windows runtime-profile close rose by 24.44% and 11.56% even as that
  fixture's load fell by 15.85% and 19.13%. Profile allocator and loader
  activity on repeated short cycles before changing pool limits.
* One Apple Silicon callback run changed speed within both samples.
  Consecutive blocks of ten cycles had medians from 67 to 216 µs
  on dev1 and 69 to 232 µs on the candidate. The other host measured
  a 17% reduction. Both runs are included. A follow-up should interleave
  shorter blocks on one host to separate scheduling effects from code
  changes. The budgeted 2,048-root warmup also took 5.4% and 9.4% longer
  on Apple Silicon.

## Resource accounting

The [resource CSV](dev2-resources.csv) covers the last revision.
The 512-root RX ranges above use three forward or reverse traversals
with eight readers. Scheduling determines how many requests arrive
together. Strided traversals and single-reader runs still use 512 pages.
The serial 100,000-root case likewise retains one RX page per root.
Reservation pooling reduces release work without making those pages
shareable. A single first call still pays for copying, checking and
indexing the whole image.

Lifecycle deltas span 512 fresh owners after 32 warmups. The harness
loads 512 exports, calls one and closes each owner. Memory counters are
bytes, CPU time is process nanoseconds and empty cells mean unavailable.
macOS supplies peak RSS only. Linux heap uses glibc's allocated-byte
counter. The process includes the Python host. These short runs cannot
exclude slow leaks.

All final jobs ended with the same descriptor or handle count as at
the start. Linux also checked for remaining children at each sample and
finished with no change in thread count. Its RSS grew by 96 and 336 KiB
and the heap counter grew by 6,752 and 7,424 bytes. Process CPU for the
512 cycles moved from 349 to 381 ms and 236 to 229 ms on Linux, and
from 359 to 313 ms and 359 to 281 ms on Windows.

A separate Windows x64 MSVC check used the dev1 SDK to build both
libraries. With a 100,000-export image and one call, six alternating
trials after warmup gave median private-byte growth of 103.91 MiB
on dev1 and 93.14 MiB on the final candidate. Median working-set
growth was 96.53 and 90.99 MiB. A 2,048-cycle run with 129 exports,
random entry order and varying counts around reservation boundaries
kept 148 handles at all 17 samples. Final RSS rose 52 KiB and private
bytes rose 24 KiB from the warmed starting point.
