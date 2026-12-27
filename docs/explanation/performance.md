# Coffee compiler benchmarks

<a id="coffee-编译器性能实测"></a>

<a id="current-toolchain"></a>

## Toolchain and module repair · 2026-12-15

The six static tools built for Linux x86-64 occupied 3,999,424 bytes in
total. The full compiler (`b4fd13a55d88`) grew by 56,584 bytes. The
native-only build occupied 1,770,112 bytes.

| Tool | Bytes |
| --- | ---: |
| coffee2 | 2,101,848 |
| tea | 543,056 |
| cfld | 85,176 |
| cfjit | 512,224 |
| cflsp | 723,104 |
| cfprof | 34,016 |

The total excludes the seed build's modular compiler (2,153,704 bytes),
162 libraries (12,437,838 bytes), 8,664-byte manifest, headers, JIT
embedding libraries and seeds. Splitting the entry produced 169 libraries.

In [thirty paired runs](../architecture/performance-paths.md#module-repair)
on the same updated sources, the session edit took 76.5 ms, down from
77.4 ms. Fresh processes took 113.4 ms, down from 118.1 ms. The edit
p95 increased to 87.2 ms for sessions and 129.7 ms for fresh processes.
Across five alternating full builds the median fell to 1.85 s from 1.90 s.
Peak memory changed little.
The [allocation probe](../architecture/performance-paths.md#allocation-evidence)
recorded 50.3 MB fewer requested bytes. [Earlier measurements](../architecture/performance-paths.md#module-trees)
used a different source tree.

## Independent provider edits · 2026-12-15

The previous Linux x86-64 compiler is `eada5edc13ff`. The full build
grew by 18,368 bytes. The native profile takes 1,655,296 bytes. The
six static tools total **3,829,416 bytes**.

| Tool | Bytes |
| --- | ---: |
| coffee2 | 1,979,832 |
| tea | 529,384 |
| cfld | 84,928 |
| cfjit | 512,352 |
| cflsp | 688,904 |
| cfprof | 34,016 |

The 2,027,208-byte modular compiler, its 152 libraries (11,605,197
bytes), the 8,101-byte manifest, headers, JIT embedding libraries and
seeds are separate. The split build uses 157 libraries.

[Fixed-input trials](../architecture/performance-paths.md#component-edits)
put split entry edits at 103.9 ms. Unchanged module builds dropped
from 53.8 to 44.9 ms. Alternating module edits improved the two imported
helpers but added 5.9 ms for the entry. Full build times overlapped.

[The CFL2 benchmark](../../coffee/ir/tools/bench_cflib.cf) emitted 56,787
bytes for 256 exports. Median decoding took 1.118 ms and code generation
2.473 ms on CPU 7, with 25 batches of 50 and ten passes respectively.
These samples preceded the final driver-only change to declaration
cache slots. The earlier 1.097 and 2.408 ms samples were slightly faster.

## Checked import views · 2026-12-15

The Linux x86-64 compiler (`da61ea555b34`) grew by 22,160 bytes from
`f677b96143cf`. The native-only build takes 1,645,936 bytes.
The six static tools total **3,806,888 bytes**.

| Tool | Bytes |
| --- | ---: |
| coffee2 | 1,961,464 |
| tea | 528,008 |
| cfld | 85,424 |
| cfjit | 512,496 |
| cflsp | 685,304 |
| cfprof | 34,192 |

The separate modular compiler is 2,006,936 bytes. Its 151 libraries total
11,391,204 bytes plus an 8,047-byte manifest. These, the optional JIT
embedding libraries, compressed seeds, headers and caches are excluded
from the tool total.

The [fixed-source measurements](../architecture/performance-paths.md#interface-edits)
gave 1,684.3 ms per full build. Entry edits took 161.5 ms with file units
and 103.5 ms with function units in the mixed workload. Module builds
pay to refresh their private import view after provider edits.

[The CFL2 benchmark](../../coffee/ir/tools/bench_cflib.cf) produced
56,787 bytes for 256 exports. Median decode took 1.097 ms and generation
took 2.408 ms in 25 batches on CPU 7 with 50 decode or ten generation
passes per batch. Generation took longer than the previous historical
sample. The runs were separate and do not isolate the cause.

## Import replay and code selection · 2026-12-15

On Linux x86-64 the full compiler (`f677b96143cf`) is 1,939,304 bytes,
8,832 bytes smaller than the previous build. The native-only compiler is
1,624,848 bytes. The six static tools total 3,772,664 bytes.

| Tool | Bytes |
| --- | ---: |
| coffee2 | 1,939,304 |
| tea | 525,368 |
| cfld | 85,456 |
| cfjit | 511,504 |
| cflsp | 676,808 |
| cfprof | 34,224 |

The separate modular compiler grew to 2,020,664 bytes. Its 150 libraries
take 11,165,813 bytes plus a 7,991-byte manifest. The tool total excludes
this development image, source files, caches, compressed seeds and the
optional JIT embedding libraries.

The [fixed-input comparison](../architecture/performance-paths.md#frontier-edits)
measured 1,663.2 ms for a whole build, 158.9 ms for an entry edit and
118.2 ms with function units. A separate like-for-like comparison with
function units enabled on both tools measured 120.0 and 117.4 ms.

The [CFL2 benchmark](../../coffee/ir/tools/bench_cflib.cf) emitted a
56,787-byte library with 256 exports. Median decoding took 1.121 ms and
code generation 2.242 ms over 25 batches pinned to CPU 7, using 50
decode and 10 code generation passes per batch. A separate reader-only
experiment on a synthetic 4,096-function directory selected one export
and its three private callees. First load fell from 14.585 to 12.768 ms.
With the index already built, reading that closure took 0.727 ms,
down from 2.698 ms. This experiment isolates name construction and cannot
predict cold application startup.

## Imported resources and modular compilation · 2026-12-15

The Linux x86-64 compiler (`4cd8968748a8`) is 1,948,136 bytes, up
17,824 bytes. The native-only compiler is 1,625,376 bytes. The static
tools `coffee2`, `tea`, `cfld`, `cfjit`, `cflsp` and `cfprof` total
3,803,384 bytes. The separate modular compiler is 1,993,688 bytes.
Its 149 libraries occupy 10,991,519 bytes plus a 7,931-byte manifest.

The [fixed-input comparison](../architecture/performance-paths.md#frame-edits)
found a whole-build median of 1,644.8 ms. Entry edits took 164.8 ms
with file units and 119.1 ms with split functions. Imported edits took
longer than in the previous build. The portable 256-export sample stayed
at 56,787 bytes. Five `bench_cflib 50 10` invocations on CPU 7 gave 25
batches per phase with median decode and code generation of 1,178.70
and 2,249.10 µs per pass.

## Portable cleanup and edit latency · 2026-12-15

The Linux x86-64 compiler (`46065fcc4250`) is 1,930,312 bytes,
11,264 more than the previous compiler. The native-only build is 1,610,464
bytes. The six static tools `coffee2`, `tea`, `cfld`, `cfjit`, `cflsp` and
`cfprof` total 3,764,680 bytes. The separate modular compiler is 1,974,344
bytes. Its 149 libraries take 10,875,854 bytes plus a 7,931-byte manifest.

[Seven paired runs](../architecture/performance-paths.md#release-edits)
on frozen `1e07f45` input put a one-line driver edit at 163.4 ms, or
118.2 ms with entry splitting. The same edits with `--modules` took
203.3 and 144.5 ms. The whole-build median of 1,647.5 ms is within the
previous range. The 256-export fixture stayed at 56,787 bytes. Five
`bench_cflib 50 10` invocations on CPU 7 gave 25 batches per phase,
with median decode and code generation of 1,162.59 and 2,217.74 µs per pass.

## File and function units · 2026-12-15

The Linux x86-64 compiler (`75e11b0782e8`) occupies 1,919,048 bytes,
11,968 more than the preceding build. The native-only compiler is
1,600,832 bytes. The six static programs `coffee2`, `tea`, `cfld`, `cfjit`,
`cflsp` and `cfprof` total 3,736,976 bytes before compression. This
excludes sources, libraries, bootstrap intermediates and test tools.
The [modular compiler](../architecture/modular-bootstrap.md) is 1,962,952
bytes. Its 149 libraries occupy 10,754,107 bytes plus a 7,931-byte manifest.

[Seven rounds](../architecture/performance-paths.md#entry-functions) on
fixed `e62a873` sources gave a whole build median of 1,656.6 ms, including
422 ms in optimization. The same compiler rebuilt one changed entry body
in 174.9 ms with ordinary file units and 130.5 ms with `--function-units`.
For `--modules` those times were 219.9 and 161.2 ms. The 100 ms goal
remains open. File units remain the default.

The [256-export benchmark](../../coffee/ir/tools/bench_cflib.cf) produced
56,787 bytes. Five invocations of `bench_cflib 50 10` on logical CPU 7
gave 25 batches per phase. The median per pass was 1,176.19 µs for decode
and 2,240.59 µs for code generation.

## Native module sets and live literals · 2026-12-15

The Linux x86-64 compiler (`a8d390037ad5`) occupies 1,896,936 bytes,
15,856 more than the preceding compiler. The native profile occupies
1,580,208 bytes. Together, `coffee2`, `tea`, `cfld`, `cfjit`, `cflsp`
and `cfprof` occupy 3,680,016 bytes before compression. The separate
[modular compiler](../architecture/modular-bootstrap.md) occupies
1,940,824 bytes. Its 149 libraries total 10,588,000 bytes and the
manifest adds 7,931 bytes.

[Seven pairs](../architecture/performance-paths.md) measured 160.7 ms
for an entry edit and 168.3 ms for two same-length string edits on fixed
input. The latter previously took 295.8 ms. The [256-export test](../../coffee/ir/tools/bench_cflib.cf)
still emits 56,787 bytes. With `bench_cflib 50 10` pinned to CPU 7,
the median of five batches was 1,172.52 µs per decode and 2,437.13 µs
per code-generation pass. This standalone test has a different workload
from the 149-library bootstrap below.

In a separate decoder-only comparison on the 149 libraries from
`ce4d4c3`, ten full reads from memory took 1,349 ms before and 1,178 ms
after the two-byte varint and sparse column changes (three samples each).
The corresponding median link fell from 737 to 726 ms. The larger decode
gain applies only to the isolated workload.

## Modular validation and static replay · 2026-12-15

The [seven-pair edit study](../architecture/performance-paths.md) fixes
the source at `a4315cd`. Ordinary incremental builds took 161.4 ms for
an entry edit and 147.6 ms for a helper that previously needed a full link.
The other helper rose from 146.6 to 148.2 ms. Modular validation took
48.1 ms unchanged and 205.6 ms for the entry edit.

The Linux x86-64 compiler (`2af93e1e0f1a`) occupies 1,881,080 bytes,
8,192 more than the preceding build. The native-only profile occupies
1,566,624 bytes. The six static executables listed below total 3,641,504
bytes. The 149 modular libraries occupy 10,398,758 bytes plus the
7,927-byte manifest. [Bootstrap checks](../architecture/modular-bootstrap.md)
compare the modular executables and the monolithic compiler separately.

## Optimizer scheduling and instruction selection · 2026-12-15

The [eight-pair study](../architecture/optimizer.md) used a fixed
`a5a3dae` source tree. The median optimizer time fell from 491.0 to
450.5 ms and end-to-end time from 1,692.6 to 1,650.4 ms. All eleven
runtime benchmarks produced the same Linux x86-64 executables as the
baseline after narrowing one rule. The [edit series](../architecture/performance-paths.md)
uses a separate baseline and includes the earlier binding work.

The full compiler from the updated source (`bcaa0de032d1`) occupies
1,872,888 bytes and native-only occupies 1,559,488. The six statically
linked Linux x86-64 programs (`coffee2`, `tea`, `cfld`, `cfjit`, `cfprof`
and `cflsp`) total 3,618,944 bytes before compression. The modular
distribution contains 10,344,423 bytes of libraries plus a 7,927-byte
manifest. These figures exclude examples, optional bindings and libraries
installed separately.

## Bounded input and native slot validation · 2026-12-15

The next build (`16c29b13195e`) measured 1,871,544 bytes for the full
compiler and 1,556,480 bytes for native-only. The modular distribution
used 10,329,054 bytes plus the 7,927-byte manifest. See the
[updated paired results](../architecture/performance-paths.md) for the
158.3 ms entry edit, the 271.4 ms full-link fallback and the separate
14-pair slot validation experiment.

## Nested owners and incremental builds · 2026-12-15

The [paired measurements and follow-up experiments](../architecture/performance-paths.md)
use `3c78dca` source for both compilers. The entry edit took 160.1 ms
with `--incremental` and 207.6 ms with `--modules`. The source-free image
hit took 38.6 ms. The [Coffee runner](../../coffee/driver/tools/measure_modules.md)
checks clean and replayed bytes separately for each compiler.

The Linux x86-64 development compiler grew by 23,112 bytes to 1,870,680.
Its SHA-256 is `06ca2408854f4079c636f483b681c8117add2a9685a20241becd643f2355f840`.
The native-only build was 1,555,632 bytes. The source-free bootstrap
used 10,325,539 bytes of runtime libraries and a 7,927-byte manifest.

<a id="class-measurements"></a>

## Flat classes and multi-object links · 2026-12-14

The full Linux x86-64 compiler grew by 26,384 bytes to 1,847,568 bytes.
Its SHA-256 is `d475fd661d5cd790bd4de9242c2844af8138f0e4a621cd6f961fbe8d9da860a7`.
The native-only profile grew by 22,032 bytes to 1,545,640 bytes.

Build the same `27467e3` sources with that revision's compiler and the
new one. Pin both to CPU 7, use `--static -j 1 --time`, independent warm
caches and alternate tool order. Change the final exit code of `usage()`
from 2 to 3 and restore it. Compare each executable with the reference
for that operation and run it without arguments. Each edit and restoration
compiled one unit, reused 145, skipped 1,537 bodies and replayed the link.
Uncached builds reproduced the original whole compiler.

| Wall time in ms, median (range) | Pairs | `27467e3` | Integrated |
|---|---:|---:|---:|
| Edit | 8 | 165.0 (161.2–177.7) | 165.3 (162.4–171.7) |
| Restore source | 8 | 163.0 (161.4–166.5) | 165.0 (162.1–167.0) |
| Whole program | 4 | 1,643.2 (1,612.0–1,704.8) | 1,680.5 (1,661.7–1,691.9) |

The whole-build median increased by 2.3% and ranges overlap. Some local
validation was still running during early edit pairs. The integrated
measurements show no reliable edit speedup. The [isolated parser comparison](../../coffee/driver/tests/test_incremental_suites.md)
used the same source revision with a smaller change set.

In a separate [modular bootstrap](../architecture/modular-bootstrap.md),
148 CFL2 units occupied 10,219,112 bytes plus a 7,872-byte manifest.
With `--link-modules . --incremental slots --verify --time -j 1`, first
generation from that directory took 811.0 ms. Five image hits and five
restorations of a missing executable alternated, taking medians of 39.9
and 42.2 ms. Every result matched the modular compiler. These timings
measure an unchanged distribution and exclude source edits.
<a id="transfer-measurements"></a>

## Verified library replay and single-file edits · 2026-12-14

The full Linux x86-64 compiler grew from 1,789,040 to 1,821,184 bytes.
The new native-only build is 1,523,608 bytes. Both reproduced their own
bytes. The full compiler SHA-256 is
`44d4d9e20ad6ee32369ff32fec72101b5d17ed8a855d3d8dd412e8433d52c603`.

For the comparison, both compilers built the same `90e7990` source tree
on logical CPU 7 with `--static -j 1 --time`. Alternate the first tool in
each pair. Use independent warm caches, change the usage exit code from
2 to 3, then restore it. Each edit compiled one unit, reused 145, skipped
1,523 bodies and matched the reference executable for that input. Whole
builds used no cache and reproduced the old seed.

| Median wall time in ms | Pairs | `90e7990` | New compiler |
|---|---:|---:|---:|
| Whole build | 4 | 1,587.5 | 1,576.5 |
| One-file edit | 7 | 168.8 | 156.6 |
| Revert edit | 7 | 166.2 | 156.2 |

The edit median improved by 7.2%. Whole-build ranges overlap. The
[frontend checks](../../coffee/driver/tests/test_module_hot_path.md)
cover cached spans starting at 1 KiB and paired integer loads on x86-64.
Linux x86-64 also gets an optional huge-page hint for large expansions.
These are combined measurements. The 100 ms edit target remains open.

For a different operation, use the current [modular bootstrap](../architecture/modular-bootstrap.md)
distribution containing 147 libraries totaling 10,024,938 bytes plus
the manifest. With `--link-modules dist --incremental slots --verify --time -j 1`,
the first source-free build took 803 ms. Five unchanged runs had a median
of 39 ms. Moving only the executable aside before each of five runs gave
a median of 41 ms to restore the output from the cached image. Every
executable matched generation one byte for byte. The cache keeps an extra
copy of the output. See the separate [22-unit replay measurement](../../coffee/driver/tests/test_unit_relink.md).
<a id="modular-measurements"></a>

## Modular bootstrap and edits · 2026-12-14

The x86-64 Linux bootstrap at `846a308` produced a 1,789,024-byte compiler with SHA-256
`69cfcb93538d95f57fcae201f0c9db79232e2c79ee1ecca6b57384ed077445af`.
The native-only profile measured 1,510,664 bytes. Both reached a fixed point.

Four pairs used the same checkout of `2c5113f` on CPU 7, alternating which
compiler ran first. Both ran `--static -j 1 --time` from the same directory,
with separate caches. Each pair included a whole build, a warm hit, a change
to the usage exit code from 2 to 3 and its reversal. Each edit compiled one
unit. The output's exit status was checked each time. Both whole builds
matched the baseline seed. These are wall-clock medians in milliseconds.

| Operation | `2c5113f` | Modular toolchain |
|---|---:|---:|
| Whole build | 1551.5 | 1561.9 |
| No source changes | 26.2 | 26.1 |
| One-file edit | 165.8 | 160.4 |
| Revert edit | 165.0 | 162.0 |

The edit remains above the 100 ms target. The full-build difference is
small relative to the observed spread. The earlier
[isolated frontend comparison](../../coffee/driver/tests/test_module_sparse.md)
uses a different sample set.

A separate [source-free test](../architecture/modular-bootstrap.md) used
the same `846a308` compiler sources. Distribution contained 147 libraries totaling
9,847,379 bytes plus the manifest. Using `--link-modules DIR --incremental CACHE --time`
took 771.2 ms to generate and cache all native units and 168.9 ms to relink
after moving the executable out of the way. These two numbers are single
runs. Five subsequent hits with the executable present had a median of
38.9 ms. Every result matched the original modular compiler byte for byte.
The measurement excludes producing the libraries and any source edits.

The existing 256-export benchmark still measured 56,787 bytes. Five samples
of 100 decodes and ten generations gave median per-pass times of 1.246 ms
and 2.260 ms on the same CPU. See the harness below.
<a id="cfl2"></a>

## Binary library cost · 2026-12-14

The [benchmark](../../coffee/ir/tools/bench_cflib.cf) builds three `-O0`
inputs in memory and measures decoding separately from machine code
generation. Run from the repository root on Linux x86-64 with matching
tools on `PATH` and a writable directory on the project disk.

```bash
mkdir -p target/measure
inc=()
for pkg in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$pkg/src")
done
coffee2 coffee/ir/tools/bench_cflib.cf "${inc[@]}" -j 1 --verify --no-cc -o target/measure/bench
taskset -c 7 target/measure/bench 100 10
```

The comparison used `55015cf` against baseline `87b07fc` and the same harness with
its original reader, writer and lower constructor. Order was old, new,
new, old on CPU 7. Medians cover ten samples per cell. Each series drops
one warmup and averages 100 decodes or ten generations per sample.
A fresh destination is created outside the timer. The generation timer
starts after decoding. Output fingerprints are checked after timing.

| Input | File bytes, old → CFL2 | Decode µs | Generate µs |
|---|---:|---:|---:|
| 2 portable functions | 209 → 155 | 8.87 → 6.52 | 11.39 → 8.40 |
| 256 portable exports | 75,989 → 56,787 | 1,429.74 → 1,227.66 | 2,357.63 → 2,281.24 |
| Global counter with string interpolation | 150,628 → 11,574 | 1,124.81 → 93.10 | 4,877.71 → 343.79 |

Both portable cases retained their instruction and machine code
fingerprints. Generated code stayed at 47 and 16,660 bytes respectively.
The runtime example retained ten of 80 functions after helper pruning.
Its reduction includes doing less work. The measurements combine codec,
storage and reachability changes. They exclude disk I/O, linking and
execution. A second runtime example, [scale](../architecture/examples/cflib/scale.cf),
fell from 74,578 to 726 bytes. Its portable and runtime variants both
returned 40 for `scale(11)` through a worker.

The full compiler grew from 1,738,960 to 1,750,240 bytes and the standalone
JIT from 483,376 to 488,080 bytes. At `55015cf` the native-only compiler used
1,475,160 bytes. The subsequent Linux CPU check brought the compiler
to 1,750,688 bytes, native-only to 1,475,592 and JIT to 486,800 at
`00e1fae`. With guest detection in Tea and the new CLI help and target
query, the standalone JIT measures 488,864 bytes and Tea 342,016 bytes
on Linux x86-64. The compiler is unchanged.

For the compiler comparison both tools built the `87b07fc` source on
the same CPU with `--static -j 1 --time`. Four paired runs alternated
the first tool. The edit changed the usage exit code from 2 to 3 and
the restore reverted it. Each rebuilt exactly one unit. Outputs for
the same input matched byte for byte across tools.

| Median wall time | Previous | Current |
|---|---:|---:|
| Full | 1,542.0 ms | 1,556.4 ms |
| Empty incremental cache | 2,100.3 ms | 2,099.3 ms |
| Unchanged | 24.8 ms | 24.9 ms |
| Edit | 162.6 ms | 162.5 ms |
| Restore | 161.7 ms | 162.2 ms |

The full-build median rose about 0.9%. This sample shows no material
improvement to incremental builds. Earlier runs below use other inputs.

## Reproduce the bootstrap

Start in a clean checkout of the version under test on Linux x86-64 or
AArch64. The [measurement script](../../coffee/driver/tools/measure-bootstrap.sh)
uses Bash, GNU time (`/usr/bin/time`), gzip, tar, sed and coreutils.
It copies the source to a fresh directory under `target/` and works there.

```bash
git rev-parse HEAD
uname -m
coffee/driver/tools/measure-bootstrap.sh
```

The script compares the committed seed with two compiler generations and
prints their SHA-256 digests. It measures a cold incremental build, an
unchanged build, an edit to the exit code of `usage()` and a restore.
It checks the output's exit code at each step, the cache hit, the single
rebuild and byte equality after restoration. Each run keeps `measurements.txt`
and stage logs in the printed directory. Remove that directory when done.

On the v0.10.0 Linux x86-64 candidate, all three binaries had SHA-256
`4a53ca51b1f88493dced7c71ef7871b5a3a850fb896c25d47d9a1dc014354dac`.
One run took 1.52 s and 1.45 s for the two generations, 1.96 s cold,
0.02 s unchanged and 0.19 s for both the edit and restore. The edit reused
127 of 128 objects. This is a local sample. For comparisons, keep the CPU,
inputs and compiler flags fixed, repeat runs and report the median and spread.

<a id="profile-builds"></a>

### Conditional imports and object receipts · 2026-12-14

On Linux x86-64 (Ryzen 9 8945HX, CPU 7), both compilers built the
`c5d7668` source, static, `-j 1 --time`. Four paired runs alternated order.
Each pair began with a fresh cache per compiler. An edit changed the usage
exit code from 2 to 3, then restored it. Each edit and restore compiled
one unit and reused 135. Executables matched across compilers for each
input. Values are median elapsed times in milliseconds.

| Operation | `c5d7668` | Conditional compiler |
|---|---:|---:|
| Full | 1448.3 | 1452.4 |
| Cold cache | 1965.6 | 1980.7 |
| Manifest hit | 23.63 | 23.67 |
| Edit | 145.45 | 144.66 |
| Restore | 145.26 | 144.03 |

The edit ranges overlap (145.01–145.74 and 143.94–145.16 ms).
Flattening took 46.5 ms, renaming 17 ms, front-end checks 19 ms, lowering
19 ms and linking 20.5 ms. Receipts avoid redundant cache work, but this
sample shows little overall change and a slightly slower cold build.

On the new checkout itself a separate `measure-bootstrap.sh` run took
1.53 and 1.51 s, 2.05 s cold and 0.15 s for an edit (139 reused).
The [profile check](../reference/profiles.md) measured 1,695,952 bytes
for full, 1,433,624 for native, 1,487,784 for an AArch64-only cross
compiler and 1,497,232 for RV64-only. Its embedded PIC object was
2,021,856 bytes before linking. All four compiler executables ran on
Linux x86-64.

<a id="host-builds"></a>

### Incremental reference reuse and host previews · 2026-12-14

Four alternating pairs built identical `9de9011` sources on logical CPU 7
of a Ryzen 9 8945HX under Linux x86-64, with `--static -j 1 --time`.
Bash `EPOCHREALTIME` measured invocation through exit. The table gives
medians and ranges in milliseconds.

| Workload | Compiler at `9de9011` | With host previews |
|---|---:|---:|
| Full | 1,420.1 (1,410.5–1,450.4) | 1,430.3 (1,414.2–1,465.9) |
| Empty incremental cache | 1,987.5 (1,943.9–2,075.2) | 1,967.9 (1,942.3–1,998.1) |
| Unchanged | 23.2 (22.9–23.3) | 23.2 (23.2–23.3) |
| Entry edit | 151.6 (149.3–172.2) | 139.2 (137.3–141.3) |
| Restore | 149.8 (147.3–157.3) | 138.9 (138.0–139.8) |

Each pair started with a fresh cache. Changing `usage()` from 2 to 3
and restoring it rebuilt one object and reused 132. Every incremental
executable returned its expected status. Outputs for each input matched
across compilers and repetitions. Median edit time fell 8.1%. Dependency
keys fell from 11 to 6 ms, source flattening from 44 to 41 ms and renaming
from 19 to 17 ms. Static link replay stayed at 20.5 ms. Full builds rose
0.7% and the ranges overlap. The [reference tests](../../coffee/driver/INCREMENTAL.md)
cover candidate filtering and invalidation. The new compiler grew from
1,624,784 to 1,661,872 bytes. The 100 ms edit target remains open.

<a id="portable-builds"></a>

### Reusing source digests and verified output blocks · 2026-12-14

Both Linux x86-64 compilers built the same `3de0197` sources with
`--static -j 1 --time` on logical CPU 7 of a Ryzen 9 8945HX. Four pairs
alternated order. Bash `EPOCHREALTIME` measured each process from invocation
to exit. Values are medians and ranges in milliseconds.

| Workload | Compiler at `3de0197` | With the portable targets |
|---|---:|---:|
| Full build | 1,366.8 (1,360.1–1,372.8) | 1,363.8 (1,357.9–1,365.5) |
| Empty incremental cache | 1,847.4 (1,837.9–1,876.1) | 1,850.5 (1,823.2–1,881.9) |
| Unchanged | 22.6 (22.5–22.6) | 22.6 (22.4–22.7) |
| Entry edit | 148.5 (148.0–148.6) | 140.1 (139.6–141.1) |
| Restore | 147.6 (146.5–151.7) | 139.5 (139.1–139.6) |

The edit changed the return code of `usage()` from 2 to 3. Each edit
and restore compiled one object and reused 128. All incremental programs
returned the expected code. Outputs for each input matched byte for byte
across compilers and repetitions. Full builds also matched one another.
Full, cold and unchanged ranges overlap. The edit improved by 5.7% and
remains above the 100 ms goal. Median flattening fell from 44.5 to 41 ms,
renaming from 18 to 17 ms and linking from 23 to 20 ms. Front-end checks
took 19 ms for both. See [the reuse checks](../../coffee/driver/INCREMENTAL.md).

With the new sources the static compiler grew by 47,824 bytes to
**1,624,784 bytes**. Both generations and the refreshed x86-64 seed have SHA-256
`7458b9874103181f8e5a7d4109bd8351e16c47df8654ab739d45ddf1656b6562`.
See [validation](../architecture/validation.md#portable-targets) for platform coverage.

<a id="method-reuse"></a>

### Reusing method bodies and declarations · 2026-12-14

Four alternating pairs on a Ryzen 9 8945HX used Linux x86-64, logical CPU
7 and `--static -j 1 --time`. Both compilers built the same `8be9c5d`
sources. Each pair used fresh caches. Wall times cover the compiler
process from invocation to exit, measured with Bash `EPOCHREALTIME`.
The table gives the median and full range in milliseconds.

| Workload | Compiler at `8be9c5d` | With method reuse and nested coroutines |
|---|---:|---:|
| Full build | 1,381 (1,375–1,418) | 1,370 (1,368–1,422) |
| Empty incremental cache | 1,915 (1,881–2,016) | 1,935 (1,876–1,982) |
| Unchanged | 24.2 (23.9–24.6) | 22.5 (22.3–23.0) |
| Entry edit | 188.1 (175.4–194.8) | 151.3 (148.9–160.1) |
| Restore | 177.5 (177.1–188.2) | 151.4 (147.5–158.5) |

The edit changed `usage()` from 2 to 3. Each edit and restore rebuilt
one object, reused 128 and replayed the static link. The harness compared
the executables byte for byte between compilers for every workload and
checked the incremental exit codes. All four edits improved. The median
empty-cache build cost an extra 20 ms, with overlapping ranges.

For the edit, [eligible method bodies](../../coffee/driver/src/incr_parse.cf)
raised the number of omitted bodies from 749 to 1,375. Both compilers
checked 157 functions and reused 2,022 ownership results. Median expansion
fell from 51 to 45 ms, renaming from 27.5 to 18 ms, front-end checks from
27 to 20 ms, lowering from 19 to 15.5 ms and linking from 27 to 23 ms.
The 100 ms target still requires roughly 51 ms of savings on this input.

The refreshed static compiler is **1,576,960 bytes** (+11,344). Its two
self-hosted generations had SHA-256
`d3a6411d88fa335104cad7dad339441ed78ee22003c240b203cbca6eabebba40`.
See the [validation record](../architecture/validation.md#nested-resume)
for coverage of invalidation, cleanup and other targets.

### Incremental imports · 2026-12-14

The driver now reads imported source as packed bytes on the incremental
disk path. A validated [import record](../../coffee/driver/src/module_parse.cf)
lets it widen just the imported prefix and copy the rest directly into the
expanded buffer. Editor callbacks still supply unsaved text. Packed digest
loops retain both lanes and check every byte. Replay still compares the
complete output after writing it.

Four pairs on Linux x86-64, Ryzen 9 8945HX, logical CPU 7, alternating
order, used the same `290455e` source snapshot with `--static -j 1 --time`.
Each compiler got a new cache per pair. The edit changes the exit status of
`usage()` from 2 to 3. Edit and restore each compiled one object and reused
127, with byte-identical outputs between compilers for all five workloads.
The first four rows use GNU time at 10 ms resolution. Parentheses give
observed ranges. The remaining rows use the compiler's timer.

| Median | 290455e | Updated |
|---|---:|---:|
| Full build | 1.37 s (1.34–1.66) | 1.35 s (1.34–1.40) |
| Empty incremental cache | 1.84 s (1.82–1.90) | 1.875 s (1.84–1.90) |
| Entry edit | 180 ms (180–190) | 170 ms (170–170) |
| Restore | 180 ms (180–230) | 170 ms (170–170) |
| Unchanged input, cache validation | 22 ms | 23 ms |
| Expansion, entry edit | 60 ms | 48 ms |
| Rename, entry edit | 24.5 ms | 25 ms |
| Front end, entry edit | 26 ms | 25 ms |
| Static link, entry edit | 27.5 ms | 27 ms |

The full build and empty cache ranges overlap. The edit saves one wall
timer tick. More work is needed to reach 100 ms. The refreshed x86-64
static compiler occupies **1,565,616 bytes** (+12,288). Its first two
self-hosted generations matched. For the next comparison, keep using the
same input across binaries rather than comparing self-builds of different trees.

### Front end and IR cleanup · 2026-12-14

The [symbol checker](../../coffee/sema/src/sema.cf) and
[type declarations](../../coffee/types/src/declare.cf) search the existing
name hash buckets for members and imported C signatures. The lexer has a
two-byte keyword path. The parser skips precedence lookup for delimiters.
The [IR optimizer](../../coffee/ir/src/opt.cf) skips passes without candidate
instructions. [Dead parameter cleanup](../../coffee/ir/src/opt_cfg.cf)
indexes incoming edges once per pass and preserves argument order.
Range narrowing stops when no bound changes.

We held the compiler input at `b548a63` on Linux x86-64. Both tools ran on
CPU 7 with `taskset`, `--static -j 1 --time`, alternating order across four
pairs. Each sequence used a fresh cache and the same output path. The edit
and restore follow the script above. All five outputs matched byte for byte
between tools. Both rebuilt one object and reused 127 on each edit.

| Median | b548a63 | Integrated |
|---|---:|---:|
| Full build | 1.465 s | 1.365 s |
| Cold incremental build | 1.980 s | 1.875 s |
| Entry edit | 190 ms | 190 ms |
| Restore | 190 ms | 180 ms |
| Unchanged input, internal validation | 22 ms | 22 ms |
| Name resolution, full build | 42 ms | 25 ms |
| Type checking, full build | 64 ms | 39 ms |
| IR optimization, full build | 456.5 ms | 414 ms |

The first four rows use GNU time at 10 ms resolution. The remaining rows
use internal timers. Full builds ranged from 1.46 to 1.53 s before and
1.36 to 1.39 s after. The median fell 6.8%. The restore saved only one
timer tick. The entry edit still spent 60 ms flattening, 25 ms renaming,
26 ms checking the front end and 27.5 ms linking. The 100 ms edit goal
remains open.

The new static compiler occupies **1,553,328 bytes** (+512). Its first two
generations both produced SHA-256
`9a91ee73b1f3b41234b10bb5cac3d0133c862ba088d8ee7a402d6cf3daec96e8`.
Three builds of the updated sources took 1.37, 1.36 and 1.36 s with
peak RSS up to 135,092 KiB (131.9 MiB).

### Comparing older snapshots

The measurements below name commits from the original release history.
Fetch the preserved [v0.10.0 release](https://github.com/nostalgiatan/coffee/releases/tag/v0.10.0)
with `git fetch origin tag v0.10.0` if a historical revision is missing.
For example, `c6c7000` in the release and `e7b5f04` on master have identical
source trees. Use a full clone for historical comparisons.

## Sparse module rewrites · 2026-12-14

The [driver](../../coffee/driver/src/module_binding.cf) stores just the replacement
text. When the source buffer has room and no prefix moves left, it expands the
source in place, starting at the end. Other inputs take one forward copy.
Name lookup hashes source spans directly. Token windows reuse the existing
tokens and include interpolation spans in the same pass.

The static Linux x86-64 compiler is **1,552,816 bytes** (+720 bytes).
Three single-process builds of the current source took 1.45, 1.44 and 1.45 s
with peak RSS of 134,764 KiB (131.6 MiB). Successive generations matched.

For the comparison below, both compilers built the same `c6c7000` checkout.
We pinned both to CPU 7 with `taskset` and used `--static -j 1 --time`.
Four pairs alternated order, each run using an independent cache and the
same output path. We changed the return value of `usage()` from 2 to 3 and
then restored it. Both versions rebuilt one object and reused 127. The
output binaries matched byte for byte across compilers at all five steps.

| Median | c6c7000 | New |
|---|---:|---:|
| Full build | 1.47 s | 1.455 s |
| Cold incremental build | 2.025 s | 1.94 s |
| Entry edit | 200 ms | 190 ms |
| Restore | 200 ms | 195 ms |
| Unchanged input, internal validation | 22 ms | 22 ms |
| Flatten, full build | 105 ms | 91.5 ms |
| Flatten, entry edit | 69.5 ms | 59 ms |
| Rename, entry edit | 25 ms | 25 ms |

The first four rows use GNU time with 10 ms resolution. The other rows use
compiler timings, with flatten and rename included in wall time. The entry
edit saved one clock tick per run. Full builds ranged from 1.46 to 1.53 s
before and 1.45 to 1.59 s after, so the small median change is inconclusive.
The 1 s full build and 100 ms single-edit goals remain open.

## 模块改名后复用记号 · 2026-12-14

在同一份 `f5bc61d` 源码上交替运行旧种子与新版，Linux x86-64，`taskset -c 7`，默认优化，`--static -j 1 --time`。按旧新、新旧、旧新、新旧的顺序测 4 对。每轮独立缓存，所有阶段固定同一输出路径。用 `/usr/bin/time` 记录墙钟和峰值 RSS，墙钟分辨率 10 ms。表中取中位数，只有最后两项取编译器计时。

| 阶段 | 旧版 | 新版 |
|---|---:|---:|
| 整编 | 1.49 s | 1.45 s |
| 首次填充增量缓存 | 1.98 s | 1.935 s |
| 修改入口 | 230 ms | 200 ms |
| 还原入口 | 230 ms | 190 ms |
| 单改中的改名阶段 | 54 ms | 24.5 ms |
| 无变化时校验缓存 | 22 ms | 22 ms |

单改把 `coffee/driver/src/main.cf` 中 `usage()` 的 `return 2` 改为 `return 3`。每次重编 1 个对象，复用 127 个。旧版四次单改均为 230 ms，新版依次为 200、200、190、200 ms。各轮的整编、冷缓存、命中、修改及还原结果分别与旧版同阶段逐字节一致。新版单改峰值约 45.3 MiB，较旧版增加约 80 KiB。样本限于这一入口和机器。

[模块改名](../../coffee/driver/INCREMENTAL.md#改名后复用记号)将普通标识符的替换位置交给解析器，省去再次扫描整个展开文本。限定名与插值内改写仍需完整分词。合并插值的临时表按外层记号数预留容量。

新版编译器 **1,552,096 字节**，增加 2,320 字节。使用新版实际源码整编的三次墙钟为 1.49、1.51、1.47 秒，峰值 134,708 KiB（131.6 MiB），三份输出均与新版种子一致。

## 跨平台标准库集成后 · 2026-12-14

Linux x86-64，逻辑核 7，默认优化、`--static -j 1 --time`。当前编译器 1,549,776 字节。用当前源码、独立入口副本自编译三次，墙钟 1.53、1.50、1.49 秒，峰值均为 134,496 KiB（131.3 MiB），程序均与种子一致。独立空缓存首次 1.99 秒。保持输出路径固定，三轮将 Linux `usage()` 的返回值从 2 改为 3 再还原，每次重编 1 个对象、复用 127 个。单改和还原均为 230、240、230 ms。还原后程序与首次增量构建相同。9 次无改动的内部校验为 21–22 ms，中位数 22 ms。

固定输入为 `61cfd2e`，用该版种子和本轮编译器交替运行两对。旧版单改两次均为 230 ms，新版两次均为 240 ms，差值为墙钟计时的一个刻度。空缓存中位数约 2.04 秒。新版一次还原达到 400 ms，另一次 240 ms。相同阶段的程序逐字节一致。整编两对分别为旧版 1.52、1.49 秒和新版 1.76、1.51 秒。样本量小且有波动，暂未证明提速。旧版、新版在相同输入上的改名阶段分别为 55、56 ms，下次优化先复查这一阶段。下节使用更早的输入，不宜直接归因于本次改动。

## 复用已校验的对象摘要 · 2026-12-13

Linux x86-64，Ryzen 9 8945HX。静态 `coffee2` 为 **1,527,104 字节**，比 `11624f0` 增加 2,768 字节。当前源码单进程自编译为 1.40、1.43、1.39 秒，三次峰值 RSS 均为 132,772 KiB（129.7 MiB）。三份产物和自举种子相同。

以 `11624f0` 源码为共同输入，逻辑核 7，默认优化、静态链接、`-j 1 --time`。同一轮分别使用旧版和新版，每轮交换顺序，四对，每次独立空缓存。改动 `usage()` 的退出码 2 → 3 再还原，重编 1 个对象、复用 125 个。整编、空缓存、单改、还原各自的跨版本产物逐字节相同。还原与空缓存的程序相同。

| 构建 | 基线中位数 | 新版中位数 | 新版范围 |
|---|---:|---:|---:|
| 整编 | 1.405 s | 1.410 s | 1.39–1.43 s |
| 空增量缓存 | 2.045 s | 1.900 s | 1.87–2.00 s |
| 修改入口 | 185 ms | 180 ms | 四次均 180 ms |
| 还原入口 | 185 ms | 180 ms | 四次均 180 ms |
| 无修改，20 次内部校验 | 21.5 ms | 21 ms | 21–40 ms |

- 墙钟计时分辨率 10 ms。完整编译变化小于该分辨率，空缓存不触发本轮的摘要复用，旧版在 1.91–2.13 秒间波动。这两项没有证据表明有稳定改善。
- 用 `strace -e trace=open,openat` 单独复测一次相同编辑，筛选以只读方式打开的 `.o`，两版均命中单对象回放并生成相同程序，次数从 **255 降至 131**。可读性检查和收据校验保留。旧版在前端读内容，回放再读一次。新版将内容校验推迟到链接前，并把摘要交给回放。前端分段 37.5 → 30 ms 包含工作移动，链接分段 27.5 → 27 ms，端到端变化看表中墙钟。
- [动态库基准与并发验收](../architecture/validation.md)单独报告首次创建、加载及百万次可信调用的批均耗时。编译器和 JIT 的时间口径不同。

## 模块改名和 IR 转发链 · 2026-12-13

同一台 Ryzen 9 8945HX，Linux x86-64。当时的静态编译器 **1,524,336 字节**，增加 864 字节。该版源码单进程自编译三次为 1.39、1.38、1.40 秒，峰值 RSS 中位数 128.7 MiB，产物与种子相同。

固定输入为 `93d579d`。用下方脚本在逻辑核 7 上交替编译四对，`-j 1 --time`，默认优化和静态链接。每次修改入口均重编 1 个对象、复用 125 个，所有同模式产物逐字节相同。

| 构建 | 基线中位数 | 新版中位数 | 新版范围 |
|---|---:|---:|---:|
| 整编 | 1.425 s | 1.425 s | 1.37–1.43 s |
| 空增量缓存 | 1.910 s | 1.925 s | 1.86–2.02 s |
| 修改入口 | 185 ms | 180 ms | 四次均 180 ms |
| 还原入口 | 180 ms | 180 ms | 180–190 ms |
| 没有修改，内部校验 20 次 | 21 ms | 21 ms | 21–22 ms |

- 由于空缓存波动较大，又交替跑了六对独立空缓存，两版中位数均为 **1.905 秒**，产物与首轮相同。首轮 15 ms 的差异没有在复测中重现。单改差值也小于墙钟的 10 ms 计时粒度。
- 整编中 `optimize` 由 465 降至 449 ms，`lower` 从 302 增至 307 ms。单改 `flatten` 由 54.5 降至 53.5 ms。局部省时未带来稳定的端到端加速。
- 单独测量别名密集的工程。入口导入 12 个单元，每单元 250 个函数，共享第 14 个模块。每个函数通过别名调用叶子函数，再声明同名局部变量。在两个版本的叶子正文间交替，排除首轮后各 20 次。[展开阶段](../../coffee/driver/src/module_scope.cf)中位数由 50 降到 20 ms，复用 13 个单元的绑定与改名后由 27 降到 18 ms。两版展开字节和绑定记录相同。这里仅测 `Flat.flatten`，编译器自身以开放导入为主。

## 共享支配分析、分段记号与重链接 · 2026-12-13

Linux x86-64，Ryzen 9 8945HX。静态 `coffee2` 为 **1,523,472 字节**，比 `059bace` 增加 6,872 字节（0.45%）。当前源码用本轮工具自编译三次，耗时 1.41、1.40、1.44 秒，峰值 RSS 中位数 **128.6 MiB**。三份产物和种子相同。下表用旧版源码作为共同输入，避免把源码规模的变化计作编译器收益。

### 固定输入与测量结果

用 `059bace` 和新工具在逻辑核 7 上交替编译 `059bace` 的源码，四对旧新、新旧交替，默认优化、静态链接、`-j 1 --time`。每组用独立空缓存，无修改试五次，再把入口 `usage()` 的返回值从 2 改为 3，最后还原。单改和还原都只编译一个对象，复用 124 个，回放静态布局。旧新工具生成的整编主对象、整编程序、增量程序和修改后的程序分别逐字节相同，退出码按 2 → 3 → 2 变化。

| 构建 | 旧版中位数 | 新版中位数 | 新版范围 | 峰值 RSS 中位数，旧 → 新 |
|---|---:|---:|---:|---:|
| 整程序 | 1.520 s | **1.460 s** | 1.43–1.49 s | 128.7 → 128.7 MiB |
| 空增量缓存 | 1.990 s | 1.940 s | 1.92–1.95 s | 102.8 → 102.8 MiB |
| 修改入口 | 215 ms | **185 ms** | 180–190 ms | 52.8 → 43.1 MiB |
| 还原入口 | 215 ms | 185 ms | 180–190 ms | 52.8 → 43.1 MiB |
| 无修改，内部校验 | 21 ms | 21 ms | 20–24 ms | 未采集 |

整编中位数降低 3.9%，单改降低 14.0%。墙钟使用 GNU time，分辨率 10 ms，各组取两个中间值的平均数。无修改只计 `cache hit` 内部时间，每版 20 次。保留系统页缓存，未锁频。可用下方 Bash 脚本复测本轮，默认基线为 `059bace`。

- 整编 `object` 为 1,331 → 1,268 ms。各段独立取中位数，`sema` 54 → 41.5、`types` 61.5 → 62、`own` 92.5 → 95、`lower` 319 → 305.5、`optimize` 509.5 → 480.5、`codegen` 248 → 234、`encode` 44.5 → 43 ms。类型与所有权检查未见改善。
- 单改时展开 61 → 54.5、改名与首次解析 24.5 → 24.5、前端 46.5 → 36、链接 39 → 26 ms。源码仍需拼接。基线工程新增 3,469,664 字节（3.31 MiB）分段记号记录，冷缓存需先写入。不能把整编和单改的阶段收益相加。
- [JIT 基准](../architecture/validation.md)的耗时与内存分别采集，区分启动、命中与模块内计算。所有测试环境和未覆盖范围见[验收记录](../architecture/validation.md)。

### 生成程序对照

Coffee 用 `-O2 --static`。同算法 C 用 GCC 15.2.0 与 Clang 21.1.8，参数为 `-O2 -march=x86-64`。同一逻辑核四种顺序轮换，记录启动到退出墙钟中位数，单位 ms。每次核对输出和退出码。三组算法、输入范围与下文上一轮一致。

| 程序 | 旧 Coffee | 新 Coffee | GCC | Clang |
|---|---:|---:|---:|---:|
| [acc](../../coffee/ir/bench/acc.cf) | 779.1 | 783.8 | 627.0 | 535.0 |
| [collatz](../../coffee/ir/bench/collatz.cf) | 308.9 | 209.5 | 233.9 | 186.4 |
| [matmul](../../coffee/ir/bench/matmul.cf) | 251.2 | 251.5 | 318.0 | 333.4 |

只有 Collatz 的主对象变化。非沙盒 x86-64 在满足条件时使用条件移动，四轮耗时从 273.9–312.1 ms 降至 194.0–227.3 ms。另两组对象各自相同，小幅时间波动不代表代码改变。`acc` 的常量取余仍慢于两种 C 编译器。这些数据不能用于推断跨语言的编译速度。

## 整编分段和组件优化 · 2026-12-13

Linux x86-64，Ryzen 9 8945HX，本轮静态 `coffee2` **1,516,600 字节**，比 `bccca0d` 小 1,272 字节。SHA-256 前缀为 `875505394d1d`。用本轮源码单进程自编译三次，耗时 1.58、1.55、1.49 秒，峰值 RSS 中位数 **128.7 MiB**，三份产物均与新种子逐字节一致。跨版本的收益用下面的同输入数据衡量。

### 同一份源码的四对测量

固定输入为 `git archive bccca0d coffee`。旧、新工具均是已验证的自举固定点。绑定逻辑 CPU 7，默认优化、自动静态链接、`-j 1 --time`，按旧新、新旧、旧新、新旧交替。每次先整编，再建独立空缓存，连续无修改运行 5 次，再把入口 `usage()` 的 `return 2` 改成 `return 3`，最后还原。核对程序输出及退出码 2 → 3 → 2。每组都只重编一个对象、复用 123 个并回放静态链接。

| 构建 | 旧版中位数 | 新版中位数 | 新版范围 | 峰值 RSS 中位数，旧 → 新 |
|---|---:|---:|---:|---:|
| 整程序 | 1.865 s | **1.545 s** | 1.53–1.55 s | 142.7 → 129.2 MiB |
| 空增量缓存 | 2.285 s | **2.045 s** | 2.02–2.06 s | 102.7 → 102.8 MiB |
| 修改入口 | 235 ms | **215 ms** | 210–230 ms | 52.8 → 52.8 MiB |
| 还原入口 | 240 ms | 220 ms | 210–230 ms | 52.8 → 52.8 MiB |
| 无修改，内部校验 | 21 ms | 21 ms | 21–27 ms | 未采集 |

前四行用 GNU time 记录命令墙钟和最大 RSS，时间精度 10 ms，偶数样本取中间两次的平均值。最后一行各 20 个进程，读取 `cache hit` 行，未含进程启动。没有清系统页缓存或锁频。新旧工具对同一份输入生成的主对象完全相同。静态链接的运行时更新了 `memcpy`，所以两个版本的最终程序分别在各自组内比较。

**整编耗时下降 17.2%，空缓存下降 10.5%，单改下降 8.5%。** 无修改没有可见变化。新工具单改时复用 122 个模块的声明位置，省略 710 个长函数体，检查 149 个函数，恢复 1,944 个。展开、改名与首次解析、前端、链接中位数为 61.5、25、47.5、38.5 ms。整编 1 秒和单改 100 ms 两项目标仍未达到。

在仓库根目录执行以下 Bash 命令可对照两版编译器。默认使用最近一轮的共同输入。复测分段记号一轮时设 `baseline=059bace`，新版选 `93d579d`。复测本节旧数据时设 `baseline=bccca0d`，新版应选 `059bace` 的编译器。先用 [自举流程](../../coffee/driver/README.md)生成当前工具。脚本保留独立的源码副本，避免编辑工作区，核对每次构建的退出码。若逻辑核 7 不可用，替换为可用的同一核。

```bash
set -eu
mkdir -p target
D=$(mktemp -d "$PWD/target/compare.XXXXXX")
export TMPDIR="$D" TMP="$D" TEMP="$D"
new="$PWD/target/coffee-seed/coffee2"
git archive "${baseline:-93d579d}" coffee | tar -x -C "$D"
cd "$D"
gzip -dc coffee/driver/seed/coffee2-x86_64.gz > old
chmod +x old
main=coffee/driver/src/main.cf
cp "$main" original
sed '/^def usage()/,/^def main()/s/^    return 2$/    return 3/' original > edited
args=("$main")
for p in driver ir ld own types sema parser lexer; do args+=(-I "coffee/$p/src"); done
for round in 1 2 3 4; do
    order=(old new)
    if ((round % 2 == 0)); then order=(new old); fi
    for name in "${order[@]}"; do
        compiler="$D/old"
        if [[ $name == new ]]; then compiler="$new"; fi
        out="$D/$round-$name"
        mkdir "$out"
        command_line=(taskset -c 7 "$compiler" "${args[@]}" -j 1 --time)
        /usr/bin/time -f "$round $name full %e %M" "${command_line[@]}" -o "$out/full"
        command_line+=(--incremental "$out/cache" -o "$out/app")
        for mode in cold edit restore; do
            want=2
            if [[ $mode == edit ]]; then cp edited "$main"; want=3; fi
            if [[ $mode == restore ]]; then cp original "$main"; fi
            /usr/bin/time -f "$round $name $mode %e %M" "${command_line[@]}"
            rc=0
            "$out/app" > "$out/usage" || rc=$?
            test "$rc" = "$want"
            if [[ $mode == cold ]]; then
                for i in {1..5}; do "${command_line[@]}"; done
            fi
        done
    done
done
```

### 对象阶段花在哪里

旧版没有细分输出。下表左列使用在 `bccca0d` 上只加入分段计时的工具，另测三次，三份结果都与旧种子相同。右列来自上面新版的四次整编。各行独立取中位数，分段测量只用于定位工作量。旧种子本身在四对测量中的 `object` 中位数为 1,658.5 ms。

| `--time` 明细 | 旧版加计时 | 新版 | 主要变化 |
|---|---:|---:|---|
| `sema` | 53 ms | 55 ms | 作用域检查与准备工作，未见改善 |
| `types` | 119 ms | 61 ms | 用符号行定位顶层声明，无泛型模块省略类型参数查询 |
| `own` | 121 ms | 93.5 ms | 先处理分支，再处理汇合点。输入变化时重新调度 |
| `lower` | 395 ms | 322 ms | 复用声明索引，SSA 定义表同时散列变量号和块号 |
| `optimize` | 543 ms | 526 ms | 五处循环识别共享实现，遇到有效回边再清空成员表 |
| `codegen` | 258 ms | 244 ms | x86-64 逐函数建立寄存器池掩码 |
| `encode` | 78 ms | 43 ms | x86-64 ELF 按节预留，重定位和符号写入最终缓冲区 |

用保留符号的普通优化编译器采样同一份输入，`cfprof --hz 2600` 分别采到 6,385 和 3,543 个样本。`memcpy` 自身占比从 15.1% 降至 7.1%。新版 `optimize_selected` 含调用占 34.7%，其中公共子表达式消除和支配关系仍值得检查。采样会干扰运行，不能用两次采样的墙钟算加速比。组件实验及验证边界见[验收记录](../architecture/validation.md)。

### 生成程序与 C 的同算法对照

在同一核上，Coffee 新旧版本均用 `-O2 --static`。独立 C 实现用 GCC 15.2 和 Clang 21.1.8，均为 `-O2 -march=x86-64`、系统默认动态链接。算术、下标和矩阵元素均为有符号 64 位。每组按四种顺序轮换，每个程序在四个位置各出现一次。用 Bash `EPOCHREALTIME` 计启动至退出，逐次核对标准输出和退出码。下表为四次墙钟中位数，单位 ms。

| 程序 | 旧 Coffee | 新 Coffee | GCC | Clang |
|---|---:|---:|---:|---:|
| [acc](../../coffee/ir/bench/acc.cf)，4 亿次平方取余累加，退出 254 | 779.3 | 781.2 | 621.4 | 533.1 |
| [collatz](../../coffee/ir/bench/collatz.cf)，起点 1 至 999,999，输出 `837799 524` | 275.7 | 275.1 | 201.2 | 171.7 |
| [matmul](../../coffee/ir/bench/matmul.cf)，640²，输出 `761796362` | 220.4 | 218.8 | 299.0 | 302.6 |

C 的 `acc` 同样使用单字段结构体与独立的 `add`、`sq` 函数。`collatz` 按奇偶分支计算，未记忆化。`matmul` 用三个 `calloc` 数组，按 i、j、k 顺序求积，初值分别为下标模 17 和模 13，逐元素滚动校验后释放。三个样例的新旧 Coffee 主对象均逐字节相同，运行时间的轻微差异落在测量范围内。矩阵用例命中了已有的[四列融合](../../coffee/ir/OPT_JAM.md)。这组结果只代表三个程序的执行速度，不能用来比较不同语言的编译吞吐。

## 声明复用、短树与静态链接回放 · 2026-12-13

Linux x86-64，Ryzen 9 8945HX。静态 `coffee2` 为 **1,517,872 字节**，SHA-256 前缀 `97624085ac5c`。用本轮源码单进程整编三次，耗时 2.44、2.36、2.37 秒，峰值 RSS 中位数 140.2 MiB。三份产物与工具本身逐字节一致。第二轮的展开、改名、对象和链接分别耗时 88、69、2,044、161 ms。对象生成仍占整编的大部分时间。

### 固定输入对照

取 `git archive 6754181 coffee` 为共同输入。用该版的工具和新版按旧新、新旧、旧新交替三对。均用默认优化、自动静态链接、`-j 1 --time`，按整程序、独立空缓存、修改、还原顺序执行。修改仅把 `usage()` 的返回值 2 换成 3，再换回 2。逐次执行增量产物，验证退出码 2 → 3 → 2。两个版本的整程序、增量原版及增量修改版分别与同模式首份产物逐字节相同。未清系统页缓存或锁定频率。

| 构建 | 旧版中位数 | 新版中位数 | 新版范围 | 峰值 RSS 中位数，旧版 → 新版 |
|---|---:|---:|---:|---:|
| 整程序 | 2.70 s | 2.41 s | 2.30–2.42 s | 138.3 → 138.2 MiB |
| 空缓存 | 3.50 s | 3.01 s | 2.93–3.16 s | 100.1 → 87.1 MiB |
| 修改入口 | 660 ms | **340 ms** | 320–390 ms | 99.9 → 50.8 MiB |
| 还原入口 | 600 ms | 360 ms | 340–370 ms | 100.5 → 51.1 MiB |
| 无修改，内部校验 | 28 ms | 25 ms | 24–31 ms | 未采集 |

前四行取 GNU time 的命令墙钟。最后一行在第一对各自空缓存构建后启动 21 个进程，取 `cache hit` 的内部时间，不含启动开销。每次修改只重编 1 个对象，复用 119 个。新版复用 118 个模块的声明位置，跳过 683 个长函数正文，检查 96 个函数并恢复 1,949 个，命中单对象链接回放。单改墙钟中位数下降约 48%，仍高于 100 ms。下方历史测量使用另一份源码与不同的机器负载，跨轮比较应以同批实测为准。

| 修改入口时的阶段 | 旧版中位数 | 新版中位数 |
|---|---:|---:|
| 展开与模块处理 | 111 ms | 86 ms |
| 解析、改名与特化 | 106 ms | 61 ms |
| 正文摘要 | 18 ms | 9 ms |
| 对象键 | 42 ms | 16 ms |
| 对象校验和前端 | 104 ms | 74 ms |
| 降低 | 24 ms | 19 ms |
| 链接、写出与发布记录 | 210 ms | 54 ms |

各段分别取中位数，不能把各段中位数相加当成一次构建。该样例的代码变化不涉及重定位或数据，能沿用布局。接口、字面量数据或多对象变化可能触发完整重查或重链接。

### 单项证据

- 独立模块绑定实验中，含别名的 120 个模块复用了 119 个，展开中位数从 231 ms 降到 168 ms。通配导入图复用了 118/119 个，112 → 116 ms，未测出加速。普通图仍要读取、拼接并对全图分词。
- 只包含解析预分配与短树的中间版本对同一输入交替保留和移走 `suites`，各五次。解析与改名中位数为 64 与 79 ms，前端为 83 与 99 ms。两个返回值分别核对热、冷路径的输出字节。见[预分配实验](../../coffee/parser/NODE_CAPACITY.md)。
- 对象键独立实验在相同输入上交替七对，正文和键计算合计 59 → 25 ms。另用逐记号查行的[独立实现](../../coffee/driver/tests/test_incremental_keys.cf)核对文件摘要。保留双路摘要的原有递推。独立的哈希循环展开与缓冲复用没有稳定收益，未采纳。

这些独立实验存在重叠，只用于选择方案。最终效果以上方集成版对照为准。复验步骤见[验收矩阵](../architecture/validation.md)。

## 词法、后端与工具集成 · 2026-12-13

Linux x86-64，Ryzen 9 8945HX，编译器 SHA-256 前缀 `8877bd8c0a46`。静态 `coffee2` 为 1,494,432 字节。对**本轮源码**执行 `-j 1 --time`，三次整编分别为 1.85、1.84、1.87 秒，峰值 RSS 中位数为 138.8 MiB。每次均与当前种子逐字节一致。第二次的展开、改名、对象和链接阶段分别为 71、64、1,576、124 ms。

为了隔离输入规模变化，另以 **`7799c01` 的源码**为共同输入，用它的种子和新版按旧新、新旧、旧新走三对。默认优化、静态链接、`-j 1 --time`。执行入口返回码按 2 → 3 → 2 核实。前三轮分别使用新缓存，命中使用第一轮空缓存构建后的 21 个进程。长任务取命令墙钟，命中取不含启动的内部检查时间。

| 路径 | 原版中位数 | 新版中位数 | 新版范围 | 峰值 RSS 中位数，原版 → 新版 |
|---|---:|---:|---:|---:|
| 整程序 | 1.90 s | 1.76 s | 1.76–1.79 s | 139.3 → 134.4 MiB |
| 空增量缓存 | 2.47 s | 2.20 s | 2.18–2.25 s | 106.7 → 98.2 MiB |
| 单改入口 | 0.74 s | 0.40 s | 0.39–0.40 s | 103.5 → 98.0 MiB |
| 还原入口 | 0.75 s | 0.40 s | 0.39–0.40 s | 103.4 → 98.1 MiB |
| 无修改 | 24 ms | 21 ms | 20–22 ms | 未采集 |

第二对的空缓存展开从 221 降至 91 ms。新版单改时仍重建一份导入索引、复用 115 份，检查 93 个函数、恢复 1,878 个，重编一个对象。展开和链接分别占 78 和 126 ms，合计约占墙钟的一半。单改入口中位数减少 46%，仍需完整绑定和链接。此结果只覆盖该入口修改，不外推到接口变更或其他机器。

### 独立测量

- [词法基准](../../coffee/lexer/README.md)按七轮轮换记录进程 CPU 中位数，计新建表、扫描和释放。1,584,492 字节的展开输入由 49.88 降至 29.90 ms，预留足额槽时由 44.26 降至 24.42 ms。129 个编译器文件逐个扫描从 43.41 降至 22.32 ms。12 个标准库文件从 0.885 降至 0.421 ms。默认展开输入列容量减少 3.03%，峰值 RSS 反增 104 KiB。
- [CIM3 映像](../../coffee/jit/README.md)命中时增加工具内容校验。独立副本用 69,638 字节的 CIR 做 11 次 `--no-run --cache`，中位数从 2.524 增至 3.111 ms。8,332,247 字节的 CIR 做 7 次，命中从 203.365 降至 190.994 ms，读取时省去一次正文复制。这组测量早于项目目录 JIT 采样映射的合入。

## 缩短导入扫描与按需优化 · 2026-12-13

固定输入为 `7799c01` 的 `coffee/`。用它的种子和集成版本 `bdb6dd79183a` 交替三对，依次为旧新、新旧、旧新。`-j 1 --time`，默认优化，静态链接。计整条命令的墙钟，命中另取首次空缓存后 21 个进程的内部计时。入口修改前后及还原后退出码为 2、3、2。

| 路径 | 原版中位数 | 集成中位数 | 集成范围 | 峰值 RSS 中位数，原版 → 集成 |
|---|---:|---:|---:|---:|
| 整程序 | 1.84 s | 1.83 s | 1.83–1.84 s | 139.0 → 133.7 MiB |
| 空增量缓存 | 2.46 s | 2.19 s | 2.18–2.21 s | 106.7 → 98.0 MiB |
| 单改入口 | 0.74 s | 0.41 s | 0.40–0.41 s | 103.3 → 98.6 MiB |
| 还原入口 | 0.74 s | 0.41 s | 0.40–0.41 s | 103.2 → 98.3 MiB |
| 无修改 | 24 ms | 21 ms | 20–21 ms | 未采集 |

整编变化在测量波动内。空缓存比同轮原版快约 11%，单改入口用时减少约 45%。第二对的空缓存展开从 218 降至 106 ms，降低从 1,268 降至 1,161 ms，链接从 197 降至 154 ms。单改时重建 1 份导入索引，复用 115 份。检查 93 个函数，恢复 1,878 个，重编 1 个对象。测试覆盖多个改动，不能据此认定某一项优化的独立收益。

- [堆](../../coffee/rt/README.md)把独立映射的每档数量上限从 8 调至 14，仍限制在每档 512 KiB。此前的 14 档压力样例三轮后保留 2,768 KiB，代价是比 8 块版本多保留 288 KiB。
- [数据回收](../../coffee/ld/README.md)独立对照中，大量未使用字符串的程序从 36,592 缩至 1,816 字节，含未使用全局变量的库样例从 1,944 缩至 360 字节。包含回收代码本身时，自举净减少仅 32 字节。

## 返回借用摘要与静态堆回收 · 2026-12-13

以 `7799c01` 的 `coffee/` 为固定输入，在同一台 Linux x86-64 主机对照该版本种子和本轮自举后的编译器（SHA-256 前缀 `76c58b4ce645`）。工具不同，程序源码相同。每轮交替顺序，固定 `-j 1 --time`、默认优化、静态链接。三个新缓存分别从空目录开始，入口 `usage()` 的退出码均按 2 → 3 → 2 核实。[复验方法](../architecture/validation.md#四条性能路径)中长任务计整个命令墙钟，无改动单列编译器内部 `cache hit` 毫秒读数，不含进程启动。

| 路径 | 原版中位数 | 本轮中位数 | 本轮范围 | 峰值 RSS 中位数，原版 → 本轮 |
|---|---:|---:|---:|---:|
| 整程序编译 | 1.87 s | 1.85 s | 1.81–1.99 s | 139.0 → 134.9 MiB |
| 空增量缓存 | 2.39 s | 2.56 s | 2.51–2.57 s | 107.1 → 98.6 MiB |
| 单改入口 | 0.74 s | 0.47 s | 0.46–0.47 s | 103.8 → 99.0 MiB |
| 还原入口 | 0.74 s | 0.45 s | 0.45–0.47 s | 103.8 → 98.9 MiB |
| 无修改，首次空缓存后各 21 次 | 24 ms | 21 ms | 20–25 ms | 未采集 |

修改入口时仍为 1 个单元重编、116 个复用。第二轮前端阶段从 286 ms 降至 63 ms，链接从 173 ms 降至 122 ms。新编译器检查 93 个函数，恢复 1,878 个。无修改的第 20 个有序样本原版为 25 ms，本轮为 24 ms。整编差值在波动范围内。**空缓存慢了约 7%**，第二轮降低阶段由 1,229 ms 增至 1,361 ms。以上对照同时包含多项改动，无法把差异单独归因于某一项。

### 单项取舍

- [静态堆](../../coffee/rt/README.md)的独立对照中，14 档各触碰并释放 8 MiB，三轮后保留的虚拟映射从 114,688 KiB 降至 2,480 KiB。单次回收压力运行的峰值 RSS 从 116,736 KiB 降至 12,532 KiB，墙钟由 0.11 s 增至 0.31 s。三对小块分配释放的中位数从 67.388 ms 增至 88.580 ms，混合替换从 47.319 ms 增至 68.868 ms。保留有界回收并继续检查热点开销。
- 在 [x86-64 样例](../../coffee/ir/tests/test_x86_binops_run.cf)的 7 个 System V 函数节中，`-O1` 的寄存器间 64 位 MOV 从 101 条减少到 72 条，指令总数从 297 条减少到 268 条，机器码从 895 字节减少到 808 字节。该统计不代表整程序加速比例。
- [按函数重开语法树](../architecture/short-ast.md)的样本只计词法、解析和范围验证，仍在独立实验阶段。

## 集成版 704459c · 2026-12-13

以下计时取自宽整数修复前。后续[修复验收](../architecture/validation.md)记录了更新后的编译器体积和测试范围。

在 Linux x86-64（AMD Ryzen 9 8945HX）上，按[验收矩阵的四条性能路径](../architecture/validation.md#四条性能路径)测量。用下列 `coffee2` 编译同一份编译器源码副本，入口为 [main.cf](../../coffee/driver/src/main.cf)，固定搜索顺序、默认优化、静态链接和 `-j 1 --time`。每次计整个命令的墙钟时间，整程序构建只计一代自编译。

每轮先整编一次，产物与 `final/coffee2` 逐字节一致。再用新的空目录做一次增量构建，保留缓存和输出，连续无改动构建 7 次。最后只把副本中 `usage()` 的 `return 2` 改为 `return 3`，再还原，各构建一次，无参数运行产物的退出码依次为 2 → 3 → 2。共 3 轮。空缓存指增量缓存，不代表系统页缓存已清空。

### 自编译结果

| 路径 | 次数 | 墙钟中位数 | 最小至最大 | 峰值 RSS 中位数 | 每次编译 / 复用单元 |
|---|---:|---:|---:|---:|---:|
| 整程序构建 | 3 | 1.85 s | 1.80–1.87 s | 139.1 MiB | — |
| 空缓存 | 3 | 2.42 s | 2.41–2.69 s | 107.0 MiB | 117 / 0 |
| 无改动，清单命中 | 21 | 23.008 ms | 22.410–28.078 ms | 未采集 | 0 / 117 |
| 单文件修改，2 → 3 | 3 | 0.74 s | 0.73–0.79 s | 103.2 MiB | 1 / 116 |
| 单文件还原，3 → 2 | 3 | 0.76 s | 0.72–0.78 s | 103.1 MiB | 1 / 116 |

**无改动**的 21 次均报告 `manifest hit`，跳过展开、解析和链接。P95 为 **28.011 ms**（升序第 20 个），最大值为 **28.078 ms**。旧版全命中仍要展开和链接，两种命中的工作量不同。

**单文件路径出现退化。** 修改和还原都慢于 `41866ec` 的 0.50 s。旧版改帮助字符串，涉及 109 个编译单元，本轮改返回码，工程有 117 个单元。源码和改动内容均不同，不能把差值归因于某项优化。本轮修改时仅重编 1 个单元，仍需执行前端检查和链接，两阶段中位数分别为 300 ms 和 167 ms。

### 计时样本与阶段

下表保留了各轮原始样本。无改动用 Bash `EPOCHREALTIME` 在命令前后取差（非单调时钟）。其余使用 GNU time（秒和峰值 RSS 的 KiB 数，除以 1024 得 MiB）。

| 轮次 | 整编 s / KiB | 空缓存 s / KiB | 修改 s / KiB | 还原 s / KiB | 无改动 7 次，按执行顺序（ms） |
|---|---:|---:|---:|---:|---|
| 1 | 1.87 / 142460 | 2.42 / 109980 | 0.73 / 106136 | 0.76 / 106632 | 23.121、22.575、22.410、22.864、23.008、23.001、22.894 |
| 2 | 1.85 / 142624 | 2.41 / 109568 | 0.74 / 105672 | 0.72 / 105340 | 23.431、22.975、22.631、23.249、22.839、22.842、22.613 |
| 3 | 1.80 / 142232 | 2.69 / 107808 | 0.79 / 105152 | 0.78 / 105584 | 28.011、25.739、25.573、24.515、25.806、26.130、28.078 |

`*.log` 中的 `--time` 各阶段分别取中位数（ms），不相加估算墙钟。空缓存每次解析 116 个模块，修改和还原每次解析 1 个、复用 115 个。模块数与上表的编译单元数分开统计。

| 路径 | flatten | rename | parse | hashes | keys | front end | lower | codegen | object | link | cache hit |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 整编 | 135 | 64 | — | — | — | — | — | — | 1476 | 164 | — |
| 空缓存 | 217 | 61 | 1 | 16 | 24 | 325 | 1252 | 219 | 91 | 199 | — |
| 无改动 | — | — | — | — | — | — | — | — | — | — | 22 |
| 修改 | 145 | 66 | 1 | 16 | 25 | 300 | 14 | 2 | 1 | 167 | — |
| 还原 | 142 | 66 | 1 | 16 | 24 | 308 | 14 | 2 | 2 | 171 | — |

### 本轮工具体积与哈希

`target/join/accept/final/` 中的静态可执行文件。x86-64 的 `coffee2` 约 1.38 MiB，与 `gen2`、`gen3` 哈希相同。AArch64 仅列未压缩种子，本轮计时均为 x86-64。

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `coffee2` | 1,448,672 | `25f044e32f27bb8725e069e5db1c416c6f81b42fc6ccb79672533456c76e1c95` |
| `cfjit` | 529,496 | `02e7fa540a77eb97a2cc36f9f5bc25dccdb1eede444b603a8d4b997ef6643293` |
| `tea` | 70,536 | `0980b558f01d97c4aeffcda8d9ad5aac998c02fbf89cda4f816c2e1451c41a8c` |
| `cfprof` | 38,632 | `37f7b8016ea1bc22610e2e535d12f7f84e3e3b65bbad27fc75059a04c7d5bec6` |
| `seed-aarch64` | 1,582,784 | `9205f053de01ab570eb6535f0497b09c423c2d839dc3986fe62840d0c61dcc70` |

---

## 历史记录 · `41866ec`

以下体积、编译时间、生成程序速度和复测命令均对应旧版。本轮未复测 `-O0` 对照或 11 项小程序基准。

2026-12-13，编译器源码 `41866ec`。Linux x86-64，AMD Ryzen 9 8945HX，单进程编译（`-j 1`），内置静态链接器。主机未锁频，未清系统页缓存。下文的时间均为墙钟时间，取五次中位数。测量期间没有并行启动其他基准。

### 体积

| 文件 | 字节 | 用途 |
|---|---:|---|
| `coffee2` | 1,393,856 | 默认优化的 x86-64 静态可执行文件，约 1.33 MiB |
| `coffee2-x86_64.gz` | 489,071 | 仓库中的压缩种子 |
| `coffee2` AArch64 | 1,517,424 | 交叉编译，压缩种子 498,643 字节 |
| `coffee2` RV64 | 1,600,384 | 交叉编译，不随仓库分发种子 |
| `cfjit` | 526,744 | 独立 JIT 命令行程序 |
| `tea` | 48,120 | 项目构建和测试 |
| `cfprof` | 38,440 | 剖析工具 |

x86-64 编译器 SHA-256 为 `d8e9415fda01b10a2052e2b21326525c6a1c7f57e58a35efd3211fe374b7ecb7`。三个目标均可从同一源码重建自身并逐字节比对。AArch64 和 RV64 使用 QEMU，未测真机性能。

### 编译整个编译器

入口是 [main.cf](../../coffee/driver/src/main.cf)。`--emit-flat` 得到 39,539 个换行符、1,500,825 字节。计时含进程启动、读入到写出一个可执行文件，不含第二轮固定点检查和其他工具构建。峰值 RSS 取各次进程最大常驻集的中位数。

| 构建方式 | 中位数 | 最小至最大 | 峰值 RSS | 产物字节 |
|---|---:|---:|---:|---:|
| 默认优化，整程序 | 1.90 s | 1.90–1.95 s | 406 MiB | 1,393,856 |
| 关闭优化 `-O0` | 1.50 s | 1.49–1.53 s | 402 MiB | 2,154,464 |
| 空的增量缓存 | 4.83 s | 4.75–4.91 s | 412 MiB | 1,429,328 |
| 全部 109 个单元命中 | 0.43 s | 0.42–0.46 s | 169 MiB | 1,429,328 |
| 只修改入口的帮助文字 | 0.50 s | 0.49–0.50 s | 183 MiB | 随输入变化 |

每次空缓存测试使用新目录。全命中测试复用第 5 个目录，并核对输出与首次增量产物相同。单文件测试在独立目录预编译入口副本，再逐次修改 `usage()` 中的字符串。每次报告重编 1 个、复用 108 个，执行后检查新字符串。最终增量编译器能重建原始的整程序编译器。

一次全命中的 `--time` 显示，模块展开 179 ms，驱动解析与改写阶段 77 ms，进入增量流程后的准备 15 ms，哈希与依赖键 54 ms，链接阶段 98 ms。前两个阶段合计约占 61%。目前优先值得测的是按文件复用展开结果和声明信息，并避免重复解析。首次增量构建需要逐单元降低和生成对象，单线程下一次性构建用整程序模式更快。

### 生成程序的速度

用两种方式生成编译器，再让它们各自以默认优化编译同一份 Coffee 源码。默认优化的编译器耗时 1.90 秒，`-O0` 构建的编译器耗时 2.75 秒。输出都与固定点产物一致。这项实际工作负载的速度比为 1.45 倍。

下表使用 [11 个基准](../../coffee/ir/bench/RESULTS.md)，每个版本预热一次，再交替运行五次。包括进程启动，所有执行都核对标准输出与退出码。最终修复后重新生成 22 个可执行文件，逐个与计时产物比对，字节全部一致。速度比为 `-O0` 耗时除以默认耗时。

| 程序 | 默认 ms | `-O0` ms | 速度比 |
|---|---:|---:|---:|
| `fib` | 152.3 | 294.9 | 1.94 |
| `acc` | 818.6 | 1805.3 | 2.21 |
| `sieve` | 481.3 | 489.3 | 1.02 |
| `collatz` | 266.1 | 434.3 | 1.63 |
| `mandel` | 239.4 | 276.6 | 1.16 |
| `sort` | 828.4 | 952.8 | 1.15 |
| `hash` | 415.5 | 482.8 | 1.16 |
| `objects` | 440.2 | 557.6 | 1.27 |
| `strings` | 330.5 | 367.8 | 1.11 |
| `matmul` | 492.6 | 525.0 | 1.07 |
| `bits` | 856.7 | 858.3 | 1.00 |

等权几何平均为 **1.29 倍**。小函数调用和递归的收益明显。位运算与筛法的差异很小，不能据此断定稳定加速。这组数据衡量 Coffee 自身优化器，未与 C、Rust 或其他编译器做同条件对照。没有测 JIT 延迟或并行编译吞吐。

### 如何复测

从仓库根目录运行以下 Bash 命令。先[构建工具](../how-to/build-the-compiler.md)。GNU time 的 `%e` 是秒，`%M` 是 KiB。

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W"
D=$(mktemp -d "$W/measure.XXXXXX")
inc=()
for pkg in driver ir ld own types sema parser lexer; do
    inc+=(-I "$PWD/coffee/$pkg/src")
done
cmd=("$W/coffee2" "$PWD/coffee/driver/src/main.cf" "${inc[@]}" -j 1 --static)
for i in 1 2 3 4 5; do
    /usr/bin/time -f '%e %M' "${cmd[@]}" -o "$D/full"
    cmp "$D/full" "$W/coffee2"
    /usr/bin/time -f '%e %M' "${cmd[@]}" -O0 -o "$D/plain"
    /usr/bin/time -f '%e %M' "${cmd[@]}" --incremental "$D/cache-$i" -o "$D/inc"
done
for i in 1 2 3 4 5; do
    /usr/bin/time -f '%e %M' "${cmd[@]}" --incremental "$D/cache-5" -o "$D/hit"
    cmp "$D/inc" "$D/hit"
done
"${cmd[@]}" --incremental "$D/cache-5" --time -o "$D/hit"
```

单个运行基准可用 `coffee2 coffee/ir/bench/acc.cf -I coffee/lexer/src -j 1 --static -o "$D/acc"`，再加 `-O0` 并另存一份。用 Bash 的 `EPOCHREALTIME` 在每次执行前后取差，核对 [expected.txt](../../coffee/ir/bench/expected.txt)。已有的 `bench/run.sh` 用于快速检查，报告最快用户态时间，统计口径不同。
