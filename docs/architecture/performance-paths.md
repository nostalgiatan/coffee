# Where the time goes in a Coffee edit

[Roadmap](roadmap.md) · [Measurement history](../explanation/performance.md) · [Reproduction tool](../../coffee/driver/tools/measure_modules.md)

<a id="local-work"></a>

## Local checking and shorter allocation lifetimes · 2026-12-15

On Linux x86-64, both compilers built the same revised driver sources.
The baseline was `c68e3cb`. The candidate's SHA-256 digest starts with
`eb5b3d815f87`. The [session runner](../../coffee/driver/tools/measure-session.sh)
pinned both modes to CPU 7 and used one worker, `--verify` and compact
links. For each compiler it alternated the order of the two modes over
30 pairs. Each edit changed one return in the entry file. The runner
checked the published bytes after every pair.

| Request | Fresh baseline p50 / p95, ms | Fresh candidate | Session baseline | Session candidate |
| --- | ---: | ---: | ---: | ---: |
| Unchanged | 27.379 / 29.022 | 27.523 / 28.406 | 19.595 / 20.215 | 19.834 / 24.622 |
| Edit | 114.654 / 134.433 | 111.950 / 124.394 | 78.519 / 83.578 | 74.986 / 82.870 |
| Restore | 112.636 / 127.338 | 109.981 / 118.217 | 78.575 / 85.313 | 74.730 / 85.207 |

A fresh process still took over 100 ms for an edit. For an unchanged
build in a session, p95 rose by 4.4 ms. Thirty samples give limited
information about the tail. The last session RSS reading after an edit
rose from 25,432 to 25,796 KiB.

Five alternating whole builds per compiler with `-j 1 --verify` gave
median times of 2.04 and 2.05 s and median peak RSS of 177,168 and
176,940 KiB. These measurements establish no gain in throughput or peak memory.

The [allocation probe](../../coffee/driver/tools/measure-allocations.sh)
used the candidate to instrument both compiler source trees and verified
the output separately. Counts are cumulative calls and bytes at the
static runtime boundary. They include storage later released or reused.

| Requested bytes | Baseline | Candidate |
| --- | ---: | ---: |
| Type checks | 14,377,502 | 16,050,446 |
| Ownership | 36,770,465 | 40,033,881 |
| IR lowering | 503,673,703 | 238,473,183 |
| Optimization | 333,423,484 | 304,043,404 |
| Code generation | 292,153,316 | 246,123,516 |
| All phases | 1,662,270,428 | 1,319,245,395 |

Lowering requests fell 52.7%. Instruction columns start at 512 plus
1.5 rows per token and the operand pool starts at 512 plus 2.5 per token.
Both can grow for dense inputs. Lowering also reuses definition and
argument storage. Optimizer work arrays, escape analysis and emission
reuse temporary buffers within their respective lifetimes. The private
type suffix and reverse loan edges add work in the front end.

Overall requests fell from 968,921 to 865,665. Bytes cleared on reuse
fell from 813,811,151 to 658,740,405. Runtime `memcpy` bytes fell from
567,168,209 to 549,490,107, although the lowering interval alone copied
about 0.77 MB more. These counters do not measure cache misses. The
[reproduction commands](#allocation-evidence) below also apply here with
`BASE_TREE` checked out at `c68e3cb`.

<a id="module-repair"></a>

## Module repair and layout reuse · 2026-12-15

Both compilers built the same updated source tree on Linux x86-64.
The baseline is `552613f`. The other label is the new compiler's SHA-256
prefix. Each [trial](../../coffee/driver/tools/measure-session.sh) pinned one
worker to CPU 7, alternated process order and changed the last return in
`usage()`. Sample counts are 30 per compiler, stage and execution mode.

| Compiler | Request | Fresh p50 / p95 (ms) | Session p50 / p95 (ms) |
| --- | --- | ---: | ---: |
| `a163f133aae7` | Unchanged | 26.973 / 27.436 | 19.506 / 19.734 |
| `b4fd13a55d88` | Unchanged | 26.849 / 36.753 | 19.270 / 19.499 |
| `a163f133aae7` | Edit | 118.087 / 120.315 | 77.362 / 81.677 |
| `b4fd13a55d88` | Edit | 113.418 / 129.698 | 76.520 / 87.219 |
| `a163f133aae7` | Restore | 116.353 / 118.422 | 77.424 / 80.085 |
| `b4fd13a55d88` | Restore | 111.445 / 122.580 | 76.553 / 78.061 |

Both edit medians fell. The edit p95 rose in both modes. A session's
last observed RSS after the edit was 25,048 KiB, down from 25,060 KiB.
Five alternating full builds with `-j 1 --verify` took 1.90 s and 1.85 s
median, respectively. Median peak RSS was 172,716 and 172,624 KiB.
The default compact linker was active throughout this timing comparison.
A provider edit and a development layout have different costs.

### Allocation evidence

The [allocation probe](../../coffee/driver/tools/measure-allocations.sh)
builds a private static x86-64 runtime for each compiler revision.
It checks the compiled output against its uninstrumented counterpart.
The input comes from the checkout containing the script in both runs.
The optional third argument points to the compiler sources to instrument.

```sh
taskset -c 7 bash coffee/driver/tools/measure-session.sh "$OLD" target/previous 30
taskset -c 7 bash coffee/driver/tools/measure-session.sh "$NEW" target/current 30
bash coffee/driver/tools/measure-allocations.sh "$NEW" target/old-counts "$BASE_TREE"
bash coffee/driver/tools/measure-allocations.sh "$NEW" target/new-counts
bash coffee/driver/tools/measure-memory.sh "$NEW" target/rss
```

| Runtime observation through the final marker | Baseline | Current |
| --- | ---: | ---: |
| Allocation requests including `calloc` | 952,849 | 946,771 |
| Requested bytes | 1,681,951,995 | 1,631,685,908 |
| Bytes passed to `memcpy` | 572,873,753 | 557,403,381 |
| Bytes cleared on allocator reuse | 829,879,470 | 795,056,229 |

The largest drop is in the interval ending at the `module AST` report,
where requests fell from 134,422,397 to 85,129,490 bytes. Ordinary
fragments use the destination arena and avoid a deep copy of the token
columns. The retained session tree still owns independent storage.
Lowering accounts for 496,625,107 requested bytes and optimization calls
`memcpy` for 177,724,864 bytes. These are useful next targets.
Counts exclude inline copies and kernel traffic. The machine denied
hardware counters, so memory bandwidth and cache misses are unknown.
The measurements do not establish a benefit for a language-wide arena
lifetime feature.

<a id="module-trees"></a>

## Module ASTs · 2026-12-15

Changing the compiler entry took **75.4 ms** in a Linux session, 15.5%
less than the prior compiler on the same input. A fresh process took
**114.4 ms**, 1.1% longer. This workload edits the final return value of
`usage()`. It does not measure an arbitrary provider or an ABI change.

| Compiler | Request | Fresh p50 / p95 (ms) | Session p50 / p95 (ms) |
| --- | --- | ---: | ---: |
| `2a79f5a84375` | Unchanged | 26.146 / 29.968 | 18.793 / 19.217 |
| `a163f133aae7` | Unchanged | 26.268 / 26.885 | 18.939 / 19.216 |
| `2a79f5a84375` | Edit | 113.151 / 129.280 | 89.200 / 96.711 |
| `a163f133aae7` | Edit | 114.391 / 116.591 | 75.417 / 82.725 |
| `2a79f5a84375` | Restore | 112.870 / 129.751 | 89.126 / 93.223 |
| `a163f133aae7` | Restore | 112.924 / 114.413 | 75.306 / 76.810 |

Run the [harness](../../coffee/driver/tools/measure-session.sh) on Linux
x86-64 from the source tree under test, with one scratch directory per
compiler. The first binary came from `3fd41b9`. Both used the new inputs.

```sh
taskset -c 7 bash coffee/driver/tools/measure-session.sh "$OLD" target/previous 30
taskset -c 7 bash coffee/driver/tools/measure-session.sh "$NEW" target/current 30
```

Each series alternates fresh and session order after warm-up and checks
the executable against the corresponding fresh build. Timings include
verification and publication. At the end of the edit stage RSS was
19,332 → 24,572 KiB with retained syntax trees. Worker lifetime peak
fell from 134,744 to 116,548 KiB. Five alternating pairs of full builds
on CPU 7 with `-j 1 --verify` took 1.82 → 1.88 s median. Median peak RSS
was 185,040 → 167,096 KiB. The extra work in a fresh process and higher
retained memory remain open costs.

<a id="warm-sessions"></a>

## Warm Linux builds · 2026-12-15

How much does it cost to change one return value and get a verified
executable? We ran the [session benchmark](../../coffee/driver/tools/measure-session.sh)
on Linux x86-64, pinned to CPU 7, with compiler `2a79f5a84375`.
Both modes use `--incremental DIR --function-units -j 1 --verify`.
Each has a separate cache and output. The test copies the compiler
sources once, changes the final `return 2` in `usage()` to `return 3`,
checks the exit status and compares executables byte for byte. It warms
each path once, alternates order and measures 30 pairs per row.
Session times include the request, validation and publication. Worker
startup and the cold build are outside the timed interval.

| Compiler sources | Request | One-shot p50 / p95 (ms) | Session p50 / p95 (ms) |
| --- | --- | ---: | ---: |
| This change | Unchanged | 25.669 / 25.928 | 18.375 / 18.630 |
| This change | Edit | 120.506 / 122.319 | **96.416 / 98.110** |
| This change | Restore | 120.118 / 122.335 | 96.568 / 97.442 |
| `62406a2` | Unchanged | 25.165 / 25.394 | 17.902 / 18.082 |
| `62406a2` | Edit | 106.232 / 108.301 | 82.972 / 84.787 |
| `62406a2` | Restore | 106.332 / 107.433 | 83.094 / 84.304 |

The first three rows predate the RV64-only publication fix. Rebuilding
the Linux x86-64 compiler after that fix gave identical bytes. Peak RSS
over the entire session including startup was 132,804 KiB. Last RSS after
restoration was 19,200 KiB. The one-shot edit alone peaked at 32,484 KiB
in warm-up. These peaks cover different lifetimes.

On the larger input, keeping the worker and its caches reduced median
edit time by 20%. This experiment measures their combined effect. It
does not isolate prefix reuse, guarantee a sub-100 ms provider edit or
cover changes during a request. For reproducibility use Bash 5, procfs
and GNU time, and choose a CPU available on the host.

```bash
taskset -c 7 bash coffee/driver/tools/measure-session.sh target/coffee-seed/coffee2 target/session-bench 30
```

A separate seven-pair one-shot comparison used fixed `62406a2` sources,
`--verify --time -j 1` and the same CPU. From `eada5edc13ff` to
`2a79f5a84375`, median full time moved from 1,737.5 to 1,734.8 ms,
including 437 to 433 ms in optimization. Hit, edit and restore moved
from 25.4, 106.4 and 105.1 ms to 25.0, 105.5 and 105.7 ms. Both
compilers produced identical outputs for like builds. These small
changes do not establish an overall one-shot speedup.

<a id="component-edits"></a>

## Entry and provider edits · 2026-12-15

On Linux x86-64 we pinned each compiler to CPU 7. Use source revision
`4bec440` for both tools, with `--verify --static --time -j 1`. A is
`da61ea555b34` and B is `eada5edc13ff`. Only the compiler invocation
is timed. Verify the exit status, saved output on restoration and
determinism of repeated edits outside the timed region.

| Median wall time in ms, seven rounds | A | B |
| --- | ---: | ---: |
| Whole program | 1,740.4 | 1,733.5 |
| Optimizer inside whole program | 459 | 435 |
| Incremental, split entry, unchanged | 29.2 | 25.2 |
| Incremental, split entry, edit usage status | 104.0 | 103.9 |
| Incremental, split entry, restore | 103.9 | 104.3 |
| Modules, file units, unchanged | 53.8 | 44.9 |
| Modules, file units, edit usage status | 193.1 | 199.0 |
| Modules, file units, edit digit boundary | 198.7 | 172.1 |
| Modules, file units, edit whitespace check | 197.9 | 172.3 |

The split test alternated tool order, changing `usage` from 2 to 3
and back. The difference between the split medians is smaller than
the run-to-run variation. The module test rotates A, B and B with
function units, changing the same entry and then two helpers in
`cheader.cf`. Restore after each edit. The third configuration took
139.3 ms for the entry change, 173.8 and 173.4 ms for the helpers.
Every edit rebuilt one unit. An unchanged build still checks input
and output contents. Pairing independent hash streams preserves both
digests and allows the CPU to overlap their multiplications.

**Regression and correction.** Switching between full and projected
class bodies could invalidate the declaration index of every file.
In a separate seven-pair test one shared slot took 209.2 ms for the
module entry edit and 182.2 ms for the first helper edit. Two bounded
slots took 199.0 and 172.7 ms. Six of the seven entry edits now rescanned
one file instead of all 149. The entry is still slower than A in the
mixed workload. Measure validation and writing separately before
changing the format or the rules for publishing a view.

### Changing one package offline

The [entry](../../coffee/driver/tools/check-import-view.sh) and
[component](../../coffee/driver/tools/check-component-edits.md) scripts
use the new compiler sources, `--modules` and `--function-units`.
After one warm pair we repeated seven change and restore pairs with
only the selected sources available. Each rebuilt one unit, reused 155
and replayed the static link.

| Live source | Edit, ms | Restore, ms |
| --- | ---: | ---: |
| Driver entry | 137.3 | 136.7 |
| Lexer package | 165.1 | 164.4 |
| Parser package | 170.7 | 171.6 |

The offline path checks the caller contracts and republishes the
selected source segments. It serves a different workload from a split
incremental entry edit.

### Calling a JIT module

[The Coffee benchmark](../../coffee/jit/tools/bench_leases.cf) keeps
three modules reachable, changes their positions and checks each result.
Four alternating process pairs on CPU 5 yielded 20 batches per point.

| Nanoseconds per call, median of batch means | A | B |
| --- | ---: | ---: |
| Three modules | 464.5 | 418.5 |
| First three of 256 | 466.0 | 424.0 |
| Last three of 256 | 471.0 | 427.5 |
| Last three of 1,024 | 488.0 | 449.0 |

Both source revisions used the same compiler for this test. Releasing
a call now updates both reader counts in one lookup per module. Reclaim
draining generations in a second walk only when necessary. A handle is
resolved again after any table compaction. The [C host](../../coffee/jit/tests/embed_churn.c)
on CPU 6 also improved from 224 to 180 ns per direct call and from
412 to 365 ns per chain call. These are medians of four process means
per version. They measure trusted calls, excluding initial compilation,
worker startup and sandbox execution.

<a id="interface-edits"></a>

## Checked import views and indexed JIT calls · 2026-12-15

Use the same `ed1addd` inputs throughout the compiler comparison. A is
`f677b96143cf`, B is `da61ea555b34`, and C is B with `--function-units`.
On Linux x86-64 pin the process to CPU 7 and pass
`--static --verify --time -j 1`. Rotate tool order for seven rounds after
cache creation. Time only the compile command. Check the executable status,
the bytes for repeated edits and every restoration outside the timed region.

| Median wall time, ms | Incremental A | B | C | Modules A | B | C |
|---|---:|---:|---:|---:|---:|---:|
| Manifest hit | 26.8 | 28.5 | 28.5 | 49.5 | 52.8 | 52.7 |
| Entry return code | 160.3 | 161.5 | 103.5 | 203.5 | 189.2 | 131.4 |
| Restore entry | 160.7 | 160.6 | 102.4 | 202.7 | 188.7 | 131.0 |
| Imported digit predicate | 145.5 | 145.8 | 149.5 | 179.7 | 197.0 | 197.9 |
| Imported whitespace predicate | 145.5 | 146.9 | 149.5 | 179.6 | 196.6 | 196.0 |
| Two imported diagnostic strings | 165.3 | 167.5 | — | 205.3 | 222.9 | — |

Change the driver usage exit from 2 to 3, the digit limit in `cheader.cf`
from 9 to 8, or the whitespace predicate from 32 to 31, restoring the
original between changes. The two-string trial changes case in two files
together and checks two compiled objects. Whole builds took 1,694.5 and
1,684.3 ms with 428 and 427 ms in optimization. That difference is small.

### Same flags on both compilers

With entry splitting on both A and B, alternate the usage edit and restore
without provider edits. The edit median fell from **119.4 to 101.9 ms**
(117.1–124.8 and 100.8–123.3 ms). Restores took 118.8 and 102.2 ms.
The 100 ms goal remains open. A representative mixed edit used 33 ms to
expand sources, 12 ms for bindings, 3 ms to hash units, 6 ms for keys,
19 ms in the front end and 24 ms linking. Only two ownership checks ran.

The first prototype overwrote token slots on transitions between full and
shortened sources. In the same mixed workload the file-based module digit
edit took 248.4 ms. Separate slots and retaining the full import plan
brought this to 197.0 ms. Writing the next offline view still costs time
when providers change. Reuse unchanged projected segments before adding
more units. Check hit overhead as a separate workload.

### Entry edits with dependency files offline

[The driver exercise](../../coffee/driver/tools/check-import-view.sh)
uses the **new** source tree and `--modules --function-units`. After priming,
seven frozen edits took 127.1 ms and restores took 127.9 ms. Each replaced
one unit, reused 154 and matched the appropriate clean binary. The
799,136-byte view includes source fragments. Keep it in the build tree.
These numbers include checking the CFL2 files and use different inputs
from the incremental pair above.

### Portable reader and JIT

The [reader microbenchmark](../../coffee/ir/tests/test_portable_selective.cf)
with `--features=readbench` isolates a reader change against `ed1addd`
using the previous compiler. With the directory already indexed, the
median of 35 batches of 32 one-body reads among 4,096 entries fell from
378 to 169 µs for exported leaves and 709 to 295 µs with private names.
Reading every body took 7.63 to 7.15 ms and 6.51 to 6.00 ms respectively
(two reads per batch). The full-read distributions overlapped. Index
construction, host startup and native code generation are outside the clock.

[Provider-position benchmark](../../coffee/jit/tools/bench_leases.cf).
Build both host sources with B. Pin to CPU 5 and alternate four process
pairs. Hold the reachable chain at three modules and move all three
through the module table. Take the median of 20 timed batches per case.

| Live modules | First provider slot | Previous ns/call | Indexed ns/call |
|---:|---:|---:|---:|
| 3 | 0 | 472.5 | 485 |
| 256 | 0 | 485.5 | 497 |
| 256 | 253 | 1,169.5 | 487.5 |
| 1,024 | 1,021 | 4,504 | 509.5 |

The index caps the cost of searching late providers in this fixture.
Early providers pay about 2–3% more. The [C host](../../coffee/jit/tests/embed_churn.c)
keeps providers early, even when the root is late. On CPU 6, using each
release's shared object, the median of four one-million-call process means
increased from 213 to 223 ns for a direct call, 401 to 426 ns for a chain,
438 to 482 ns for the sparse table and 411 to 570 ns for a late root.
Those four comparisons include the compiler and library changes. They
do not show a general speedup. Prioritize the short chain and isolate
host overhead before extending the index.

<a id="frontier-edits"></a>

## Import discovery and optimizer changes · 2026-12-15

Use frozen `a0160e8` sources for both compilers. A is `4cd8968748a8`.
B is `f677b96143cf`. C uses B with `--function-units`. Pin the Linux
x86-64 driver to CPU 7 and pass `--static --verify --time -j 1`. Rotate
the order over seven rounds, with separate caches and a restore between
edits. Each edited image ran and matched its earlier bytes. Restores
matched the primed image. The table gives median wall time in milliseconds.

| Change | Incremental A | B | C | Modules A | B | C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| No edit | 26.9 | 26.7 | 26.8 | 49.3 | 49.2 | 49.5 |
| Entry return value | 163.3 | 158.9 | **118.2** | 205.9 | 204.6 | **145.9** |
| Restore entry | 165.9 | 160.1 | 116.7 | 206.0 | 204.5 | 144.1 |
| Imported digit test | 148.1 | 146.6 | 145.8 | 179.4 | 177.9 | 178.1 |
| Imported whitespace test | 146.6 | 147.3 | 146.7 | 179.6 | 177.3 | 178.0 |
| Two file edits | 167.4 | 164.7 | — | 209.0 | 207.1 | — |

The entry edit changes the usage exit from 2 to 3. In a separate
alternating comparison with function units enabled on **both** tools,
this edit took 120.0 ms in A and 117.4 ms in B. Most of the difference
between A and C comes from splitting the entry file. The whitespace edit
in `cheader.cf` got slightly slower with regular incremental units.
Whole builds fell from 1,686.3 ms to 1,663.2 ms and the optimizer phase
from 423 to 421 ms. The whole-build ranges overlap.

### What still costs time

C rebuilt one unit and reused 152. The [import plan](modular-bootstrap.md#reusing-import-discovery-after-an-edit)
replayed 147 frozen sources and detected the changed input. Median times
were 41 ms for flattening, 15 for renaming, 8 for hashes, 7 for keys,
19 for the front end and 23 for the link. Phase medians do not sum to
the wall median. Whole source reconstruction still dominates this edit.

1. Cache token columns relative to each immutable segment. Measure a
   version that rebases only consumed spans. Compare cold and warm
   diagnostics, including UTF-8 locations and changed line counts.
2. Try validating the used declarations of each consumer before rebuilding
   its environment. Invalidate on changed layouts, inline bodies, lookup
   order and inferred return origins. Measure an imported edit separately.
3. Compare a changed-range ELF patch with replaying a full output. Require
   exact image equality and a fallback after changed section sizes.

### Checked JIT calls

The [C host](../../coffee/jit/tests/embed_churn.c) ran on CPU 6 with
four alternating pairs per mode. Each process checked one million calls
in ten batches after setup and the first call. Median nanoseconds per call
include the host's result check.

| Entry placement | A | B |
| --- | ---: | ---: |
| Single module | 230 | 211 |
| Three reachable modules | 433 | 395 |
| Root before 253 shadowed providers | 430 | 401 |
| Root after 253 shadowed providers | 2,668 | 391 |

A handle index reduces the cost of resolving generations after a call.
Compaction rebuilds the index. A release can move a later record, so a
call keeps stable handles through callbacks. The test covers trusted
in-process calls. It does not measure sandbox startup or peak memory.

<a id="frame-edits"></a>

## Portable owners and compiler edits · 2026-12-15

Use the compiler source at `a3a633c` for all three columns. A uses
`46065fcc4250`, B uses `4cd8968748a8`, C adds `--function-units` to B.
The Linux x86-64 measurements pin one job to CPU 7 with
`--static --verify --time -j 1`. Use separate primed caches, rotate
execution order and compare the median wall time in milliseconds over
seven rounds. Each edited image must run with the expected status and match
its own earlier output. Restores must reproduce the original image.

| Change | Incremental A | B | C | Modules A | B | C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| No edit | 27.0 | 27.2 | 26.9 | 49.8 | 49.0 | 49.2 |
| Entry return value | 164.2 | 164.8 | **119.1** | 205.3 | 203.7 | **146.2** |
| Imported digit test | 146.9 | 152.6 | 150.7 | 179.4 | 182.6 | 181.1 |
| Imported whitespace test | 146.6 | 148.1 | 151.9 | 179.4 | 179.3 | 179.9 |
| Two file edits | 169.0 | 166.4 | — | 205.3 | 204.4 | — |

The entry change replaces `return 2` with `return 3` in the driver.
The two imported edits change the digit upper bound and the space
constant in `cheader.cf`. Whole builds took 1,647.2 ms in A and
1,644.8 ms in B. The optimizer median moved from 420 to 412 ms.
The whole-build ranges overlap. The digit edit slowed down. The new
compiler has no demonstrated general speedup for single-file edits.

In C the entry edit rebuilt one unit and reused 152. Flattening took
43 ms, renaming 15, hashes 8, keys 7, front end 18, lowering 1 and
linking 22. These phase medians are rounded and need not sum to the
wall median. A segment cursor improved a synthetic 2,048-unit parse by
5.9% but cost 2.6% on a single large library. Approach the 100 ms goal
by skipping validated source reconstruction before doing more work on
lowering. A hit must still check missing import candidates, declarations,
return origins, input digests and the identity of inlined bodies.

### Runtime results and size

The combined Linux JIT was compared with A using the same
[C host](../../coffee/jit/tests/embed_churn.c), CPU 6, four alternating
pairs per mode and one million checked calls per sample. The median
nanoseconds per call exclude setup and the first call.

| Mode | A | B |
| --- | ---: | ---: |
| Direct | 223.7 | 227.6 |
| Three modules | 465.7 | 424.6 |
| 256 modules, early entry | 784.4 | 423.7 |
| 256 modules, late entry | 3,404.5 | 2,663.9 |

The registry reuses traversal storage under the lock and clears the
visited slots on success or failure. Entry search and release still
scan the module table. The direct control regressed about 1.7%.
This measures serial invocation only.

An isolated [cleanup](../../coffee/ir/tests/test_portable_cleanup.cf)
experiment measured ELF symbol sizes before and after joining repeated
drops. Selecting one of three nested owners shrank from 940 to 467
bytes on x86-64, 1,164 to 652 on AArch64 and 1,248 to 636 on RV64.
These figures describe generated function size. They do not measure
application throughput.

<a id="release-edits"></a>

## Reusing the flattened source buffer · 2026-12-15

The compiler at `1e07f45` was just over the previous allocation hint of
2,097,152 elements. A probe on the unchanged source requested 2,121,126
elements including edit space. Growing the wide text during a manifest
miss copied the old prefix and lost the page hint. The new cap is
2,621,440 elements (20 MiB), with a 4,096-element margin. The actual
allocation still follows the previous verified size. An old receipt cannot
authorize skipping input checks. A larger project can grow past the cap.

All programs below compiled the same `1e07f45` sources in the same paths.
A used the previous compiler `75e11b0782e8`, B used `46065fcc4250`
and C turned on `--function-units` in B. Pin to logical CPU 7 on Linux
x86-64 and use `--static --verify --time -j 1`. Prime separate caches,
rotate the order over seven rounds and report median wall milliseconds
including process startup. The two-message test used file units only.

| Edit | Incremental A | B | C | Modules A | B | C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Unchanged | 26.8 | 26.9 | 27.0 | 49.6 | 49.3 | 49.5 |
| Entry body | 175.9 | 163.4 | **118.2** | 216.5 | 203.3 | **144.5** |
| Restore entry | 174.8 | 163.0 | 118.0 | 216.0 | 203.2 | 144.5 |
| Digit test in `cheader.cf` | 158.3 | 145.7 | 146.4 | 189.5 | 177.2 | 178.6 |
| Whitespace test in `cheader.cf` | 157.8 | 145.3 | 146.2 | 190.5 | 177.5 | 179.0 |
| Two messages | 180.0 | 168.1 | — | 217.8 | 204.4 | — |

The [earlier procedure](#entry-functions) applies here with the entry
edit on line 369. Each changed executable ran, its restored image matched
its own cold build and single edits compiled one unit. A and B reused
147 others, C reused 152. The two-message edit compiled two units and
reused 146. Each edit used link replay. A full build took 1,650.9 ms
in A and 1,647.5 ms in B. The ranges overlap (1,630.5–1,675.5 and
1,623.2–1,669.1 ms). Optimization medians were 423 and 418 ms.

### Closing the remaining gap

The best median here is 18.2 ms over budget. For example, one split
entry edit spent 42 ms flattening, 16 ms renaming, 18 ms in the front
end and 22 ms linking. It skipped 1,611 bodies. Profile positive and
negative import checks together, then test sharing immutable source
spans between flattening and binding. Compare byte positions, diagnostics
and the output image against a clean build after every change. A cache hit
bypasses this work, so measure unchanged invocations separately. Splitting
the entry does little for a helper inside an imported file.

<a id="entry-functions"></a>

## Splitting the entry file · 2026-12-15

The [development build](modular-bootstrap.md#function-units) can emit
separate units for ordinary entry functions. The test changed the last
`return 2` in `usage()` to `return 3`, executed the resulting compiler and
required exit 3. Restoring the input had to restore exit 2 and the original
image bytes for that configuration. Every timed edit rebuilt exactly one
unit. The split command reused 152 others, up from 147 in the file build.

Same Linux x86-64 machine, logical CPU 7, warm OS cache, seven rounds,
`--static --verify --time -j 1`. All three commands built the same
`e62a873` source archive. A used the old compiler (`7b55cd7b9b5b`), B
used `75e11b0782e8` and C added `--function-units` to B. Rotate command
order and give each a separate cache under the same pathname. Times below
are median process wall times in milliseconds. Startup is included.
The second two-file experiment alternated A and B only.

| Input | Objects A | B | C | Modules A | B | C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| No edits | 26.8 | 26.7 | 27.0 | 50.1 | 49.4 | 49.7 |
| Entry body | 176.9 | 174.9 | **130.5** | 226.8 | 219.9 | **161.2** |
| Restore entry | 177.4 | 175.1 | 131.2 | 223.1 | 219.0 | 158.7 |
| Change digit in `cheader.cf` | 161.4 | 159.2 | 159.0 | 203.2 | 193.1 | 194.2 |
| Change trim test in `cheader.cf` | 160.6 | 157.8 | 158.8 | 195.9 | 195.8 | 193.0 |
| Change two messages | 182.3 | 180.1 | — | 219.7 | 216.7 | — |

A single cold observation for A/B/C took 2.164/2.175/2.672 seconds with
objects and 2.678/2.662/2.653 seconds with modules. The object result
requires repeated cold runs to separate overhead from noise. Splitting
stays opt-in. These tests measure build time and output correctness.
They do not quantify the cost of missed inlining in a deployed application.

For a whole build, A and B took 1,658.5 and 1,656.6 ms. Their optimization
medians were 429 and 422 ms. The 1.9 ms wall difference is too small to
claim a general speedup. The fixed input produced stable images of
1,907,080 and 1,906,904 bytes. The current compiler itself has more code.

### Where the next 30 ms could come from

On the entry edit B → C, lowering went from 26 to 1 ms and the front end
from 25 to 18 ms in object mode. In module mode unit generation went from
55 to 2 ms. The split object build still spent 54 ms flattening, 15 ms
renaming, 8 ms hashing, 6 ms constructing keys and 22 ms linking. Phase
medians need not add up to the wall median. The **100 ms goal remains open**.

1. Profile the already validated bytes of unchanged imports. Reuse packed
   spans without expanding every byte when neither a binding nor a location
   changes. Keep negative probes and interpolation streams in the key.
2. Separate receipt verification from native relocation time. Measure a
   one-object replay that streams unchanged ranges into the new file and
   checks them in the same pass. Require a byte match with a fresh link.
3. Extend splitting to a selected imported file only after measuring the
   helper edit, caller invalidation, cache growth and runtime of small calls.
   A global switch that creates a unit for every function would multiply
   file and key scans.

Use the [edit sequence](#paired-measurements) below. For C add the flag
to each source command, including the cold and unchanged builds. The
[regression](../../coffee/driver/tests/test_function_units.cf) checks
restoration, interface changes and distribution damage independently.

## Sharing graph analysis and measuring edits · 2026-12-15

Both compilers built the same `bbc4411` sources on Linux x86-64. A is
`bbc4411` (`a8d390037ad5`). B is the integrated compiler (`7b55cd7b9b5b`).
Use the [edit sequence](#paired-measurements), one job on logical CPU 7,
`--static --verify --time`, warm OS caches, separate compiler caches and
seven pairs alternating order. Restore each input before the next edit.
The two-message rows are from the preceding timing run of B (`843a71a25050`)
before the final branch-rejection fix. That fix preserved the whole image
of this input both at defaults and with `--strength=7`.
For the two-file case, change `cannot read` to `cannot READ` in `cheader.cf`
and `wasm requires functions` to `wasm REQUIRES functions` in `wasm.cf`.
Require exactly two compilations and 146 reuses. All edited and restored
images ran with the expected exit code and repeated bytes per variant.

| Median milliseconds | Incremental A | Incremental B | Modules A | Modules B |
|---|---:|---:|---:|---:|
| Unchanged | 26.6 | 26.5 | 49.0 | 48.9 |
| Entry edit | 164.4 | 162.6 | 204.8 | 203.4 |
| Restore entry | 163.2 | 162.3 | 204.1 | 203.4 |
| Edit `hg_digit` | 146.5 | 145.4 | 180.4 | 177.2 |
| Edit trim comparison | 146.9 | 145.4 | 180.9 | 177.2 |
| Two messages | 169.4 | 168.2 | 208.4 | 205.0 |
| Restore both | 169.3 | 168.4 | 208.8 | 205.1 |

Whole builds took 1,645.4 → 1,621.3 ms (ranges 1,636.6–1,714.0 and
1,610.0–1,661.8). The [optimizer](optimizer.md#sharing-analysis-across-rounds)
measured 437 → 421 ms (433–459 and 420–424). Code generation changed.
The fixed input produced 1,896,936 and 1,896,616 bytes, each stable
across its seven runs. The integrated compiler itself is larger because
its own source includes new features.

### Why an entry edit still takes over 100 ms

The ordinary entry ranges overlap at 162.8–165.4 and 161.7–163.7 ms.
Modular hit times were close. There is no reliable large
edit speedup here. For B the median phase times were 43 ms flatten,
15 rename, 7 hashes, 7 keys, 24 front end, 26 lower, 6 codegen and 26 link.
Do not add nested counters to parent totals.

A separate timing build before the UTF-8 path fix inserted `phase` calls
in the driver. Each of seven edits and restores matched its uninstrumented
output byte for byte. These probes guide the next experiments.

| Region | Median ms | Next experiment and correctness check |
|---|---:|---|
| Include expansion | 19 | Measure packed source reads separately from import resolution. Recheck every missing lookup when a new file appears. |
| Token spans | 13 | Compare packed row decoding with re-lexing by span length. Require all five token columns to match on indentation and interpolation boundaries. |
| Suite parsing | 15 | Skip repeated parsing of unchanged signatures only with identical token slices and declaration order. Compare error locations on a cold build. |
| Specialization after parsing | 1 | Avoid further tuning of nested names for this input. The separate 400-local-class collision case fell from 6.61 to 0.37 ms. |
| Object completion to replay read | 13 | Separate artifact validation from plan decoding. Keep changed and unchanged object digests checked. |
| Image read and row replay | 4 + 3 | Reuse verified input bytes only within the current link. Compare a clean image after each edit and restore. |

Even removing all include and token time would leave about 131 ms.
Measure work repeated inside type, ownership and lowering before expanding
the cache format. A useful acceptance test is identical diagnostics and
an identical executable on alternating changed, restored and malformed inputs.

## Same-length edits and object identity · 2026-12-15

Compare the `ce4d4c3` compiler A (`2af93e1e0f1a`) with B
(`a8d390037ad5`) on **the same ce4d4c3 compiler sources**. Linux x86-64,
CPU 7, one job, warm OS caches, seven pairs alternating order. The
[command and edit sequence](#paired-measurements) uses
`--static --verify --time -j 1` and either `--incremental cache` or
`--modules cache`. Time process launch through exit. Execute the result
and compare bytes outside the timing interval. Medians in milliseconds.

| Operation | Incremental A | Incremental B | Modules A | Modules B |
|---|---:|---:|---:|---:|
| Unchanged | 26.4 | 26.5 | 48.2 | 48.4 |
| Edit entry | 161.5 | 160.7 | 205.1 | 201.0 |
| Restore entry | 160.4 | 161.3 | 204.6 | 201.3 |
| Edit `hg_digit` | 146.7 | 145.3 | 179.2 | 177.6 |
| Edit trim comparison | 147.1 | 145.7 | 179.3 | 178.4 |
| Edit two messages | 295.8 | 168.3 | 337.3 | 206.5 |
| Restore both | 296.8 | 167.4 | 336.8 | 205.7 |

The last two rows use fresh caches. After a cold build for each tool,
repeat unchanged, edit, restore seven times. In `coffee/driver/src`,
replace `cannot read` with `cannot READ` in `cheader.cf` and
`wasm requires functions` with `wasm REQUIRES functions` in `wasm.cf`
together. Both versions rebuilt two objects and reused 146. A performed
a full link. B replayed both changes, reducing median link time from
153 to 27 ms in ordinary mode and from 157 to 30 ms in module mode.

An independent [two-file test](../../coffee/driver/tests/test_restore.cf)
isolates a second issue. A class's last method used to inherit the
address-taken status of a later function's namesake. Skipping that body
changed the generated code for `WasmBody.emit`. A's original and restored
images were 1,924,680 and 1,924,632 bytes. B restored the same 1,923,960
bytes in both modes (SHA-256 prefix `2f4b0dae148c`). A changed length,
a different reference or a modified discarded literal still needs a full
link. The [regression suite](../../coffee/driver/tests/test_unit_relink_many.md)
also checks restoration after a damaged last input.

For a fresh whole-program build the median fell from 1,639.0 to
1,628.3 ms. Optimizer time fell from 438 to 432 ms. These are combined
measurements. The [isolated control-flow change](../../coffee/ir/OPT_CFG_REENTRY.md)
skipped 44.7% of reachability and merge scans but showed no reliable
whole-stage improvement on its own. The small unchanged-build and
entry-restore increases above are within the sample spread.

**Next measurement.** An ordinary entry edit still spends 43 ms expanding
sources and 15 ms rewriting names, followed by front-end checks (24 ms),
lowering (26 ms) and linking (26 ms). Measure how much of expansion is
spent rebuilding unchanged text versus validating dependency candidates.
Try retaining verified byte spans and applying only the changed name edits.
Keep exact lookup order, misses, shadowing and diagnostics as acceptance
criteria. Eliminating the entire link would still miss 100 ms.

## Modular validation and small discarded functions · 2026-12-15

One previously slow compiler edit now takes **147.6 ms** on Linux x86-64.
The **100 ms** goal applies to edits including validation and linking.
The 48.1 ms modular hit below requires unchanged inputs.

A is the `a4315cd` compiler (`bcaa0de032d1`). B is the integrated compiler
(`2af93e1e0f1a`). Each compiled the same `a4315cd` sources. Each mode
had its own copy, cache and executable. After a cold build per tool,
alternate A/B order across seven pairs on CPU 7, with warm OS caches.
Use the [edit sequence below](#paired-measurements) for both
`--incremental cache` and `--modules cache` with the same include order,
`--static --verify --time -j 1` and output path. Each row is the median
process wall time in milliseconds, excluding the subsequent executable
check. All edits and restores recompiled one unit and reused 147. Repeats
of each edit and all restored executables matched their own tool's output
byte for byte.

| Source operation | Incremental A | Incremental B | Modules A | Modules B |
|---|---:|---:|---:|---:|
| Unchanged | 26.6 | 26.2 | 146.2 | 48.1 |
| Edit `usage` | 163.6 | 161.4 | 210.8 | 205.6 |
| Restore `usage` | 163.4 | 162.5 | 211.9 | 204.8 |
| Edit `hg_digit` | 278.2 | 147.6 | 311.0 | 181.4 |
| Edit `hg_trim` | 146.6 | 148.2 | 181.6 | 180.3 |

* [Static replay](../../coffee/ld/src/relink.cf) retains the original bytes
  of discarded functions of at most 64 bytes with no relocations. These
  stay in the local layout receipt. Restoring the previous object from the
  prior executable and receipt must reproduce its full digest. A mismatched
  layout, modified relocation or failed reconstruction forces a full link.
  `hg_digit` previously forced that fallback in all seven pairs. All seven
  now replay. Median link time was 153 → 24 ms for ordinary edits and
  155 → 26 ms for modular edits. The ordinary `hg_trim` median **rose 1.6 ms**.
  Its ranges overlap (146.1–148.8 and 147.3–149.7 ms).
* [Module manifests](modular-bootstrap.md) now validate the distribution as
  well as the local build. Reusing an unchanged build skips source expansion.
  After an edit, carry the object receipt to the final validation pass.
  Five additional pairs comparing the two candidate implementations measured
  188.6 → 179.8 ms for a modular `hg_trim` edit after removing a duplicate
  object read. Failed validation triggers fresh checks and regeneration.
* A separate nine-pair experiment retained source bytes from manifest probes.
  It moved unchanged builds from 26.6 to 27.9 ms, entry edits from 164.0 to
  166.7 ms and `hg_trim` from 148.8 to 146.2 ms. The implementation was
  dropped. Only scratch space for the streaming digest is shared across files.

The [full-build optimizer study](optimizer.md) uses a separate baseline
and isolates the optimizer changes from the earlier binding work.

## Paired measurements

The input is the compiler source at `3c78dca` for both tools. A is the
v0.10.1 compiler (`d475fd661d5c`). B is the integrated development compiler
(`bcaa0de032d1`) for ordinary incremental edits. The five modular pairs used
the preceding build (`06ca2408854f`). Each invocation used CPU 7, `--static --verify --time -j 1`.
Wall times include startup. These are local measurements with a warm OS page
cache. Compiler caches are independent. Order alternates by pair.

| Operation | Pairs | A median, ms | B median, ms | B range, ms |
|---|---:|---:|---:|---:|
| Unchanged source, manifest hit | 7 | 26.5 | 26.4 | 26.1–26.5 |
| Entry edit, ordinary incremental | 7 | 198.7 | 158.3 | 157.5–161.2 |
| Entry restore | 7 | 199.4 | 159.6 | 157.7–165.4 |
| Leaf edit, `hg_trim` | 7 | 186.0 | 144.7 | 143.9–159.3 |
| Leaf edit, `hg_digit` | 7 | 315.9 | 275.6 | 272.8–284.8 |
| Cold source build, `--modules` | 5 | 2824.9 | 2794.0 | 2789.2–3106.0 |
| Entry edit, `--modules` | 5 | 250.7 | 207.6 | 206.4–213.1 |
| First source-free link, empty native cache | 5 | 786.7 | 778.1 | 772.7–785.8 |
| One library changed, source-free replay | 5 | 68.3 | 68.1 | 66.4–68.7 |
| Source-free image hit | 5 | 39.4 | 38.6 | 38.4–40.1 |

The ordinary series used Bash `EPOCHREALTIME` around each compiler process.
Start each tool with a cold cache. In each round build unchanged, change
the last return of `usage()` from 2 to 3 and restore it. In
[cheader.cf](../../coffee/driver/src/cheader.cf), change the upper digit
from `'9'` to `'8'` in `hg_digit`, restore, then change the first space
comparison from 32 to 31 in `hg_trim` and restore. Check that each change
recompiles one unit, record the link mode, run the result and compare each
restored binary with that tool's original. The [modular runner](../../coffee/driver/tools/measure_modules.md)
uses a monotonic clock and also checks clean builds and uncached links.
Availability of an already compiled library excludes the source front end
from the source-free measurements. Report these separately.

## What changed

* [Binding rewrites](../../coffee/driver/src/module_binding.cf) validate each
  affected interpolated string and keep the surrounding token table.
  Entry rename fell from 55 to 16 ms. Flattening took 43 and 42 ms,
  the front end 24 ms for both, lowering 27 and 26 ms and linking 23 and
  23 ms. Independent phase medians need not add up to the median wall time.
* [Static replay](../../coffee/driver/src/incr_hit.cf) checks several
  changed objects against the same previous image. The [ELF reader](../../coffee/ld/src/relink.cf)
  sizes its scratch storage from the input. In a separate eight-object
  experiment with 128 discarded helpers per part, exact sizing changed
  median source time from 43.8 to 42.3 ms and source-free time from
  20.6 to 19.4 ms. These small differences need more samples.
* [Branch CSE](../../coffee/ir/src/opt_cse.cf) skips walking ancestors for
  predicates defined in the current block, except unsigned upper bounds.
  An earlier signed comparison can still imply such a bound. An instrumented
  self-build counted 1.82 million avoidable ancestor visits out of 2.57 million.
  The isolated change saved 23 ms in optimization on one host input.
* The [CFL2 reader](../../coffee/ir/src/cflib_index.cf) allocates exported
  names at their validated width. On 256 synthetic exports, isolated index
  medians were 461 and 465 µs before, 220 and 226 µs after. Full decoding
  varied around 2.5 ms with no clear gain. A prepared index and a single
  selected function still require validation of the original file.
* A [task frame](../../library/std/src/tasks.cf) stores its first owner
  inline. A prototype completing 200,000 one-buffer frames took 27.9 ms
  against 34.8 ms with separate storage. Dropping after one yield took
  29.2 against 32.7 ms. These tests called the step directly and exclude
  scheduler latency. The [slot tests](../../library/std/tests/test_task_owner_slots.cf)
  cover reuse and reverse destruction.

## Follow-up measurements on the integrated compiler

* A 149-unit [source-free rebuild](modular-bootstrap.md) scans a library
  and a slot for each unchanged unit. One reusable 16 KiB buffer replaces
  298 buffer requests. Newly generated slots also reuse hash prefixes when
  recording object, key and seal digests. In 14 alternating pairs on the
  same distribution, median hot-link time was 39.07 ms before and 38.98 ms
  after. The ranges overlap. The reduction in allocation requests is
  established, while a timing benefit remains unproven.
* A flattening probe found 147 source units, 140 packed import hits and
  255 failed lookups with 101 distinct spellings. Keep those probes in
  order so a file created between searches can still change resolution.
  Fusing the token hash into decoding removed a traversal of 544,314
  words but both variants took 43 ms at the median. Keep them separate.
* The development entry edit checked 291 functions and reused 2,206.
  A reduced entry with fewer external references checked 124 functions
  and brought front-end time from 25 to 19 ms. This changes the workload.
  Measure how many methods are marked for inlining only because their
  class is named. Keep the complete dependency set for invalidation.
* A two-function ELF experiment restored discarded text from a private
  snapshot. A simultaneous live and discarded edit then matched a clean
  link. Six changes to metadata, relocation sites or data still failed
  the comparison. The production linker continues to require a full
  reconstructed digest. Measure the storage cost of a bounded snapshot
  before changing the receipt format.
* The [JIT export table](../../coffee/jit/src/loader.cf) retained a peak
  of 353 IDs in a synthetic sequence of 8,192 generations with 32 fresh
  names each. Deferring compaction in a larger alternating workload
  avoided 127 rebuilds but increased cumulative allocated capacity by 32%.
  Keep the current threshold. Measure duplicate scans during immediate
  retirement and the final unpin separately from host alias registration.
  The container probe cannot establish process RSS or concurrent safety.

## Next experiments and acceptance criteria

1. **Reduce common edit cost.** Flatten and rename take 58 ms even after
   token reuse. Measure reuse of source bytes already read by the manifest
   probe inside the same invocation. Preserve failed lookups, search order,
   file identity, conditional imports, source diagnostics and changes of
   equal length. Compare cold and warm outputs and rejection diagnostics.
2. **Bound layout costs.** Measure receipt growth, hits and misses on
   applications with many unused helpers. Keep the full-link fallback for
   larger functions and relocation-bearing discarded sections. Compare
   with a clean link before expanding eligibility.
3. **Profile checked bodies and native slots.** Measure reusable dependency
   summaries and native code regeneration independently. Compare both
   successful and rejected edits with a clean build. Track peak memory
   alongside latency and preserve every ownership diagnostic.
4. **Measure before adding more IR scans.** Earlier profiling attributed
   about 33 ms to aggregate load splitting and 28 ms to range checks.
   Test cheap predicates inside existing scans. Preserve edge operands,
   unsigned bounds and back edges. Reject any change that regresses the
   verifier or cross-target fixed points.
