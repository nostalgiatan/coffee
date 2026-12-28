# dev2 • First-call latency, compiler storage and checked calls

This follows [the previous workspace measurements](dev2-workspace.md).
Every job builds [v0.13.0-dev1](https://github.com/nostalgiatan/coffee/commit/62bea9b0232b7f66817975ff95d998b8f27cfd1d) as A. B is the named revision, including all earlier changes.
Use the [public fixtures](../../coffee/jit/tools/perf/README.md).
All measurements below come from native jobs except the explicitly
marked local Windows checks.

[Timings](dev2-tails-timings.csv) give absolute P50, P95 and P99 in
nanoseconds and changes relative to A. [Resource deltas](dev2-tails-resources.csv)
cover CPU, memory, handles, descriptors, traversal and prediction.
Empty fields indicate an unavailable counter or a test added later.

| Revision | Change | Actions |
| --- | --- | --- |
| [`53f9bad`](https://github.com/nostalgiatan/coffee/commit/53f9bad6d0667c4fc47742985d60d012717ca032) | IR-only load, adjacent unmap and arity dispatch | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52211995330) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52211995347) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52211995384) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52211995353) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52212010351) |
| [`3234b53`](https://github.com/nostalgiatan/coffee/commit/3234b53295829372c38bf8e7e3bf4db925c49692) | Workspace, constant scopes, periodic patterns and page packing. Rejected by the reload gate | [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52213167504) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52213167472) [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52213167399) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52213167503) |
| [`1ad7481`](https://github.com/nostalgiatan/coffee/commit/1ad748151e4f501368307c77c8a55b5e194f3756) | Finalizer and live workspace reload check | [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52213574508) [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52213574484) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52213574413) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52213574364) |
| [`2fa2943`](https://github.com/nostalgiatan/coffee/commit/2fa294395d286c80471af3f1d2e4350b4e68e158) | Detach primary literals and globals before reuse | [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52214444807) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52214444701) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52214444730) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52214444746) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52214481822) |
| [`85c7fce`](https://github.com/nostalgiatan/coffee/commit/85c7fce6f136912ec9df1ee7ae0582a6c739f4bb) | Packed independent export names | [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52215860784) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52215860598) [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52215860599) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52215860592) |
| [`15efec3`](https://github.com/nostalgiatan/coffee/commit/15efec38b1d553338bf9534d6a4f1b77fab41107) | Retain scratch after repeated demand and narrow the release scan | [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52216711116) [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52216711046) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52216711042) [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52216711077) |
| [`f178014`](https://github.com/nostalgiatan/coffee/commit/f178014d579f310360ebdad5003c92d9f0480ef2) | Expand only selected names and extend paired process runs to macOS and Windows | [Unified](https://github.com/nostalgiatan/coffee/actions/runs/52217592256) [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52217592347) [Windows](https://github.com/nostalgiatan/coffee/actions/runs/52217592338) [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52217592466) [ci](https://github.com/nostalgiatan/coffee/actions/runs/52219170240) |

All summary tables below compare `f178014` with dev1. Six revisions
passed the resource gates, for 48 paired jobs. The local replay
recomputed 12,096 distributions from the individual JSON samples.
Scope percentiles come from the C harness.

The reload test rejected `3234b53`. After 512 Linux unloads, live heap
grew from 79,376 to 293,344 bytes. Windows grew by 98,304 bytes in
256 unloads. Two new compiler tables and the empty slots they owned
survived library finalization. The next revision frees all three after
the last scheduler joins. It adds a reload test that also compiles
functions. The original heap limits still apply. The failed revision
does not contribute to either CSV.

## What changed

* The embedding path starts at IR and avoids source-level compiler
  allocations. The first cold compilation can borrow the initial
  reader. A Linux fixture had 65 literal bytes and two globals, so
  requiring an empty literal pool ruled it out. Once the primary
  image owns those bytes, the reader clears its literal offsets,
  names, globals and object data. Only verified independent units
  can reuse it. Later units refill live IR columns and receive a fresh
  generator. A single cold call releases the original scratch on return.
  Subsequent misses can retain a private reader after its second distinct
  root, subject to the size and generation checks. Collisions, cancellation and retirement leave no pointer
  into a movable module table.
* Dense indexed modules without imports store a separate copy of
  their NUL-terminated export spellings as bytes. The registry keeps
  its own table. Independent units expand only the names needed for
  validation. Adjacent name IDs share one offset, so a short selection
  is ordered by name ID before writing boundaries. A stale binding hint still needs a full lookup.
  Independent checks for length, terminators, generation, row and
  address remain in place.
* Adjacent owned mappings can share one unmap on Unix. On Windows
  each allocation keeps its original release address. The release
  scan only covers the interval of published slots, including
  promoted code. Moving a block never creates a slot outside it.

## One cold call and close

Each sample creates a new owner, loads the 512-function image, calls one
named function and closes the owner. The process has already measured
smaller images. Each job checks 100 results after a warm-up. The main
probe runs A then B in job 1 and B then A in job 2. The same job checks
the input digests. Compare within rows. Changes are B/A − 1. Each
timing column below is in µs and uses P50 unless labelled otherwise.

| Target / job | Load | First | First P95 | First P99 | Close | Cycle |
| --- | --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 417.9 → 292.3 (-30.1%) | 35.6 → 18.2 (-49.0%) | 43.0 → 22.5 (-47.8%) | 49.0 → 25.1 (-48.8%) | 19.8 → 15.6 (-20.9%) | 477.8 → 329.4 (-31.1%) |
| Linux x64 2 | 534.9 → 375.6 (-29.8%) | 49.2 → 28.5 (-42.1%) | 62.1 → 35.1 (-43.5%) | 70.6 → 41.0 (-41.9%) | 37.6 → 30.3 (-19.5%) | 628.9 → 438.1 (-30.3%) |
| macOS arm64 1 | 458.3 → 304.2 (-33.6%) | 36.9 → 27.0 (-26.8%) | 178.1 → 121.0 (-32.1%) | 213.8 → 134.8 (-37.0%) | 11.6 → 5.0 (-56.4%) | 506.4 → 335.1 (-33.8%) |
| macOS arm64 2 | 585.4 → 382.6 (-34.6%) | 53.0 → 38.3 (-27.8%) | 205.8 → 225.5 (+9.6%) | 229.6 → 389.5 (+69.6%) | 14.0 → 7.0 (-50.4%) | 650.0 → 434.6 (-33.1%) |
| macOS x64 1 | 857.1 → 582.1 (-32.1%) | 127.2 → 87.6 (-31.1%) | 153.5 → 111.8 (-27.2%) | 188.8 → 125.3 (-33.6%) | 56.6 → 27.1 (-52.2%) | 1057.1 → 707.7 (-33.1%) |
| macOS x64 2 | 896.0 → 496.3 (-44.6%) | 143.5 → 73.8 (-48.6%) | 218.2 → 120.6 (-44.7%) | 274.3 → 177.9 (-35.2%) | 59.5 → 25.0 (-57.9%) | 1113.1 → 606.3 (-45.5%) |
| Windows x64 1 | 503.9 → 217.2 (-56.9%) | 36.2 → 14.1 (-61.1%) | 40.9 → 17.1 (-58.2%) | 53.5 → 18.9 (-64.7%) | 44.1 → 4.2 (-90.4%) | 583.0 → 247.6 (-57.5%) |
| Windows x64 2 | 696.2 → 290.6 (-58.3%) | 54.5 → 21.8 (-60.0%) | 66.5 → 30.3 (-54.4%) | 76.1 → 41.4 (-45.6%) | 54.9 → 6.0 (-89.1%) | 814.4 → 321.4 (-60.5%) |

The following **P99** values are also in µs. The first three measure
the short cycle. The last two use the separate instrumented fixture
and include a second distinct call. Quantiles of sums come from
complete samples.

| Target / job | Through first | Close | Cycle | First with probes | Second with probes |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 537.8 → 337.3 (-37.3%) | 34.9 → 24.8 (-29.0%) | 561.7 → 376.2 (-33.0%) | 54.3 → 28.6 (-47.4%) | 52.0 → 44.7 (-14.1%) |
| Linux x64 2 | 722.3 → 576.2 (-20.2%) | 53.2 → 46.8 (-12.1%) | 756.4 → 623.3 (-17.6%) | 70.8 → 42.6 (-39.8%) | 57.6 → 54.3 (-5.7%) |
| macOS arm64 1 | 1526.0 → 1034.2 (-32.2%) | 51.5 → 25.2 (-51.2%) | 1577.5 → 1057.0 (-33.0%) | 218.5 → 175.7 (-19.6%) | 140.2 → 108.0 (-23.0%) |
| macOS arm64 2 | 1601.5 → 2900.5 (+81.1%) | 59.3 → 86.0 (+45.0%) | 1647.0 → 2943.4 (+78.7%) | 236.5 → 247.9 (+4.8%) | 265.6 → 95.4 (-64.1%) |
| macOS x64 1 | 1169.5 → 765.8 (-34.5%) | 97.4 → 36.7 (-62.3%) | 1244.5 → 808.2 (-35.1%) | 199.4 → 158.3 (-20.6%) | 156.8 → 164.1 (+4.7%) |
| macOS x64 2 | 2332.0 → 877.9 (-62.4%) | 147.8 → 59.3 (-59.8%) | 2526.2 → 907.2 (-64.1%) | 455.1 → 173.3 (-61.9%) | 414.3 → 131.0 (-68.4%) |
| Windows x64 1 | 594.5 → 428.6 (-27.9%) | 73.5 → 51.3 (-30.2%) | 647.9 → 433.1 (-33.2%) | 57.3 → 33.8 (-41.0%) | 39.2 → 33.2 (-15.3%) |
| Windows x64 2 | 909.5 → 505.7 (-44.4%) | 93.6 → 54.6 (-41.7%) | 966.1 → 511.7 (-47.0%) | 74.0 → 48.3 (-34.7%) | 73.3 → 44.4 (-39.4%) |

The final revision also runs six pairs of fresh processes per job, alternating
the order. Each process measures one module size. Values below are
medians of the six 512-entry results per side. This isolates allocator
history from the smaller fixtures. A single 100-sample P99 depends on
very few observations.

| Target / job | First | First P99 | Close | Close P99 | Cycle |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 32.7 → 16.1 (-50.8%) | 47.4 → 26.4 (-44.3%) | 18.2 → 5.7 (-68.6%) | 31.5 → 7.3 (-76.9%) | 457.5 → 277.3 (-39.4%) |
| Linux x64 2 | 44.6 → 24.3 (-45.6%) | 68.6 → 38.8 (-43.4%) | 31.8 → 12.6 (-60.4%) | 48.1 → 21.1 (-56.2%) | 627.5 → 363.8 (-42.0%) |
| macOS arm64 1 | 37.4 → 26.3 (-29.7%) | 222.8 → 139.9 (-37.2%) | 11.8 → 5.1 (-57.1%) | 70.5 → 25.5 (-63.8%) | 509.8 → 335.2 (-34.2%) |
| macOS arm64 2 | 46.2 → 31.8 (-31.2%) | 339.6 → 297.2 (-12.5%) | 12.5 → 5.4 (-56.8%) | 98.9 → 36.4 (-63.2%) | 536.6 → 349.6 (-34.8%) |
| macOS x64 1 | 134.0 → 84.0 (-37.3%) | 193.3 → 174.8 (-9.6%) | 57.8 → 27.1 (-53.0%) | 108.1 → 101.8 (-5.8%) | 1077.2 → 688.5 (-36.1%) |
| macOS x64 2 | 120.9 → 87.1 (-28.0%) | 212.7 → 261.3 (+22.9%) | 53.7 → 26.5 (-50.7%) | 117.4 → 255.1 (+117.3%) | 1005.8 → 684.2 (-32.0%) |
| Windows x64 1 | 40.7 → 15.9 (-61.0%) | 66.7 → 27.6 (-58.5%) | 51.5 → 5.3 (-89.7%) | 74.0 → 39.5 (-46.7%) | 613.3 → 296.7 (-51.6%) |
| Windows x64 2 | 56.0 → 23.8 (-57.5%) | 88.7 → 44.6 (-49.6%) | 60.8 → 8.2 (-86.6%) | 85.4 → 39.1 (-54.2%) | 841.0 → 369.5 (-56.1%) |

The Linux jobs used fewer minor faults per fresh process (4,072 → 324
and 6,843 → 829, medians). CPU fell from 46.75 to 28.68 ms and from
64.61 to 38.01 ms. No major faults were recorded. The change in live
name storage and page activity is consistent with allocator pressure.
These samples do not attribute a cost to any particular allocator call.

The Intel Mac results need care. Earlier revision `2fa2943` saw a
512-entry first-call P99 of 1,625 µs versus 105 µs in job 1. On the
final revision both main jobs improved, including the instrumented
fixture. The second fresh-process job still had a first-call P99 above
3 ms in one process **on each side**. Its median of six P99 values rose
from 213 to 261 µs. Keep the individual trials and check a dedicated
host before setting a latency target.

On Apple silicon the second primary job had higher P99 for first
call (+69.6%), close (+45.0%) and total cycle (+78.7%). Its six
fresh-process pairs went the other way. Neither test establishes
the cause of the spikes.

## Background compilation

P50 in µs. First and second use the instrumented probe. The last two
columns use another owner, grant the full background budget after the
first call and wait for completion. The probe then makes 256 calls
before closing.

| Target / job | First | Second | All ready | Close after drain |
| --- | --- | --- | --- | --- |
| Linux x64 1 | 39.4 → 21.6 (-45.3%) | 34.4 → 26.2 (-23.9%) | 4459.3 → 3997.0 (-10.4%) | 40.9 → 52.8 (+29.0%) |
| Linux x64 2 | 53.2 → 31.5 (-40.8%) | 49.2 → 39.4 (-19.9%) | 5808.4 → 5176.6 (-10.9%) | 57.0 → 62.6 (+9.9%) |
| macOS arm64 1 | 55.2 → 42.0 (-23.9%) | 32.2 → 31.5 (-2.1%) | 4683.5 → 4221.0 (-9.9%) | 55.5 → 57.2 (+3.2%) |
| macOS arm64 2 | 56.5 → 34.6 (-38.8%) | 40.6 → 30.5 (-24.8%) | 6086.0 → 5851.6 (-3.9%) | 100.2 → 94.1 (-6.1%) |
| macOS x64 1 | 154.3 → 120.7 (-21.8%) | 116.9 → 87.6 (-25.0%) | 11184.7 → 9676.2 (-13.5%) | 113.5 → 70.0 (-38.3%) |
| macOS x64 2 | 155.4 → 85.0 (-45.3%) | 119.1 → 63.2 (-46.9%) | 10802.4 → 7967.7 (-26.2%) | 111.8 → 52.5 (-53.0%) |
| Windows x64 1 | 29.1 → 15.7 (-46.0%) | 22.9 → 18.0 (-21.4%) | 5001.5 → 4717.6 (-5.7%) | 116.5 → 88.9 (-23.7%) |
| Windows x64 2 | 57.4 → 28.8 (-49.9%) | 36.4 → 27.3 (-25.0%) | 6629.5 → 5724.3 (-13.7%) | 109.7 → 49.7 (-54.7%) |

Linux reached all-ready sooner in both jobs, but closing the fully
compiled owner was slower. This path includes joining the scheduler
and releasing all code mappings. The timings do not separate those
two costs. It is a different workload from closing after a single call.

## Checked zero-argument FFI

Times in ns per call, P50 across 100 blocks of 4,096 calls. The
fixture returns a literal integer. The scope can use it directly
only for a proven pure, single-block return of an i64 constant.
Batch figures are amortized per output. They do not measure a
general function invocation. A stateful function that returns the
same number still runs once per row. The C test checks its counter,
token validity and results. Intel Mac job 1 regressed on scope P50
(+14.5%) despite the improvement on the other seven jobs.

| Target / job | Named | Bound | Scope | Batch |
| --- | --- | --- | --- | --- |
| Linux x64 1 | 90.532 → 78.865 (-12.9%) | 60.431 → 53.758 (-11.0%) | 4.823 → 3.740 (-22.5%) | 1.340 → 0.188 (-86.0%) |
| Linux x64 2 | 119.457 → 105.114 (-12.0%) | 80.629 → 73.233 (-9.2%) | 6.085 → 5.102 (-16.2%) | 2.653 → 0.249 (-90.6%) |
| macOS arm64 1 | 136.719 → 103.149 (-24.6%) | 98.999 → 65.918 (-33.4%) | 6.836 → 4.639 (-32.1%) | 1.465 → 0.244 (-83.3%) |
| macOS arm64 2 | 126.343 → 102.783 (-18.6%) | 89.111 → 65.430 (-26.6%) | 6.592 → 4.639 (-29.6%) | 1.465 → 0.244 (-83.3%) |
| macOS x64 1 | 286.865 → 247.314 (-13.8%) | 228.271 → 171.021 (-25.1%) | 18.555 → 21.240 (+14.5%) | 1.709 → 0.488 (-71.4%) |
| macOS x64 2 | 596.191 → 210.693 (-64.7%) | 468.750 → 148.438 (-68.3%) | 31.982 → 17.578 (-45.0%) | 3.174 → 0.488 (-84.6%) |
| Windows x64 1 | 130.176 → 80.359 (-38.3%) | 102.136 → 59.106 (-42.1%) | 5.908 → 4.736 (-19.8%) | 1.465 → 0.098 (-93.3%) |
| Windows x64 2 | 158.154 → 102.698 (-35.1%) | 124.756 → 72.986 (-41.5%) | 8.105 → 7.397 (-8.7%) | 2.783 → 0.171 (-93.9%) |

## Eight readers and periodic demand

The traversal uses 512 cold entries. Each job includes a permutation
and three adjacent traversals with eight readers, plus serial controls.
RX is a count of runtime executable pages (4 KiB on Linux and Windows,
16 KiB in the macOS image layout). It excludes data and allocation slack.
The final column is executable space after all 100,000 sparse-probe
entries have run.

| Target / job | Permuted RX pages | Adjacent B pages | Permuted ms | Periodic hits / 120 | 100k RX MiB |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 512 → 26 | 18 | 27.8 → 20.7 | 0 → 120 | 390.6 → 6.2 |
| Linux x64 2 | 512 → 26 | 18–21 | 43.8 → 33.9 | 0 → 120 | 390.6 → 6.2 |
| macOS arm64 1 | 512 → 59 | 19–24 | 42.4 → 41.1 | 0 → 120 | 1562.5 → 24.7 |
| macOS arm64 2 | 512 → 152 | 24–29 | 32.0 → 28.9 | 0 → 120 | 1562.5 → 24.7 |
| macOS x64 1 | 512 → 26 | 12–18 | 66.6 → 91.2 | 0 → 120 | 1562.5 → 24.7 |
| macOS x64 2 | 512 → 29 | 15–31 | 103.6 → 91.7 | 0 → 120 | 1562.5 → 24.7 |
| Windows x64 1 | 512 → 26 | 17–18 | 38.2 → 27.9 | 0 → 120 | 390.6 → 6.2 |
| Windows x64 2 | 512 → 26 | 18–19 | 38.8 → 44.4 | 0 → 120 | 390.6 → 6.2 |

Four recent reservations keep movement metadata. When no pin, reader
or edit blocks movement, up to four complete groups of 16 short,
relocation-free images fit on one newly sealed page. A failed check
leaves the previous addresses intact. A delayed pin can change the
final page count. Python scheduling also affects traversal time.

In the permuted test, Linux and Windows used 26 pages in both jobs,
down from 47 in the preceding development report. The ARM Mac used
59 and 152. Traversal slowed down on the first Intel Mac and the
second Windows job even with fewer pages.

The three signed step patterns are (+1,+7), (+11,−4,+2) and
(−9,+2,−6,+1). Each gets ten trials per job. After training on two
periods, the test grants four speculative roots and **waits** for
them before timing four calls. Hits describe those trained patterns.
They say nothing about arbitrary order or the cost of prefetching.
The default budget remains zero.

## Resource checks

After 32 warm-ups the probe closes 512 fresh owners. It samples every
64 cycles. The memory columns are final minus initial process counts.
CPU includes the measurement harness. The last column uses a different
probe and a single 100,000-function load and first call.

| Target / job | CPU ms | RSS KiB | Heap KiB | Private KiB | 100k through first ms |
| --- | --- | --- | --- | --- | --- |
| Linux x64 1 | 250.7 → 162.8 | 24.0 → 164.0 | 8.3 → 4.2 | — | 124.0 → 81.2 |
| Linux x64 2 | 295.6 → 218.5 | 568.0 → 160.0 | 6.6 → 4.2 | — | 157.6 → 99.2 |
| macOS arm64 1 | 447.9 → 318.9 | — | — | — | 189.1 → 141.2 |
| macOS arm64 2 | 427.2 → 296.8 | — | — | — | 164.2 → 93.7 |
| macOS x64 1 | 616.2 → 364.2 | — | — | — | 346.4 → 150.5 |
| macOS x64 2 | 570.9 → 322.6 | — | — | — | 530.4 → 116.4 |
| Windows x64 1 | 218.8 → 140.6 | -244.0 → -68.0 | — | -4.0 → -32.0 | 94.2 → 71.8 |
| Windows x64 2 | 296.9 → 187.5 | 804.0 → 136.0 | — | 824.0 → 92.0 | 113.3 → 79.0 |

Linux reports six file descriptors and one thread at every checkpoint.
The probe also checks for child processes. Both candidate jobs recorded
4,256 bytes of additional live glibc heap over 512 owners. The separate
512-cycle shared library reload tests grew by 1,632 bytes with empty
owners and 4,096 bytes after actual compilation (limit 8,192). The two
Windows jobs kept 188 handles and reported zero additional live bytes
after 256 library reloads with 8,192 registrations. The tests bound
growth for the measured interval. They cannot exclude slower leaks.

Local Windows checks on the same revision covered the following cases.

* After 128 warm-ups and 2,048 shuffled owner cycles, handles stayed at
  147. RSS changed by −4 KiB and private memory by +24 KiB.
* Six alternating 100,000-entry trials per side gave medians of
  216.99 → 143.15 ms through the first call, 96.92 → 60.73 MiB of
  additional working set and 104.04 → 62.37 MiB of private memory.
* 128 owners with eight callers and changing budgets completed
  16,248 demand roots and 264 speculative roots. Two simultaneous
  pinned scopes held their original addresses through 100 trials.
  The callback test ran 160 replacements per side.
* 48 generations per side verified 192 variable-length names with
  overlapping prefixes after overwriting the caller's input. Invalid
  checksums, missing names, wrong arity and repeated close were rejected.
  The report validator rejected 20 malformed inputs.

The [final CI run](https://github.com/nostalgiatan/coffee/actions/runs/52219170240)
passed ten jobs. The x86-64 seed, gen1, gen2 and final compiler matched.
The cross-compiled AArch64 seed matched the committed one. The
[unified JIT matrix](https://github.com/nostalgiatan/coffee/actions/runs/52217592256)
passed all six jobs. Several native jobs needed a retry before GitHub
assigned a Mac. The earlier `53f9bad` CI run also needed a retry after a
CLI timeout. The timeout limit was unchanged.

## Reproduce

Download the two Linux, two Windows and four native Mac artifacts
from the last row of the Actions table. Extract each into its own
artifact-named folder inside `results`. From the checkout root run

```sh
python3 -B coffee/jit/tools/perf/report.py results merged \
  62bea9b0232b7f66817975ff95d998b8f27cfd1d \
  f178014d579f310360ebdad5003c92d9f0480ef2
```

Keep the default zero background budget for first-response workloads.
Bind stable signatures once. Grant a small optional budget after the
first result when the consumer has recurring demand. Measure with
representative traffic before increasing it. A pinned scope can delay
packing, so release it as soon as the host finishes its batch.
