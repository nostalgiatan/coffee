# Where the time goes in a Coffee edit

[Roadmap](roadmap.md) · [Measurement history](../explanation/performance.md) · [Reproduction tool](../../coffee/driver/tools/measure_modules.md)

On this Linux x86-64 host, changing the compiler entry point took **160.1 ms**
with ordinary incremental compilation. An edit to a small helper took **276.6 ms**.
Both rebuilt one object. Only the first could reuse the executable layout.
The 100 ms goal applies to source changes, including all validation and linking.

## Paired measurements

The input is the compiler source at `3c78dca` for both tools. A is the
v0.10.1 compiler (`d475fd661d5c`). B is the integrated development compiler
(`06ca2408854f`). Each invocation used CPU 7, `--static --verify --time -j 1`.
Wall times include startup. These are local measurements with a warm OS page
cache. Compiler caches are independent. Order alternates by pair.

| Operation | Pairs | A median, ms | B median, ms | B range, ms |
|---|---:|---:|---:|---:|
| Unchanged source, manifest hit | 7 | 26.5 | 26.6 | 26.2–27.3 |
| Entry edit, ordinary incremental | 7 | 199.7 | 160.1 | 157.5–164.2 |
| Entry restore | 7 | 199.5 | 159.9 | 158.2–220.7 |
| Leaf edit, `hg_trim` | 7 | 186.7 | 146.4 | 145.5–149.9 |
| Leaf edit, `hg_digit` | 7 | 319.1 | 276.6 | 273.5–285.0 |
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
  Entry rename fell from 54 to 16 ms. Flattening was 43 and 42 ms,
  the front end 24 and 24 ms, lowering 27 and 27 ms and linking 23 and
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

## Next experiments and acceptance criteria

1. **Reduce common edit cost.** Flatten and rename take 58 ms even after
   token reuse. Measure reuse of source bytes already read by the manifest
   probe inside the same invocation. Preserve failed lookups, search order,
   file identity, conditional imports, source diagnostics and changes of
   equal length. Compare cold and warm outputs and rejection diagnostics.
2. **Separate discarded code from layout.** The `hg_digit` case spent
   153 ms in link against 23 ms for `hg_trim`. A byte in discarded text
   could not be reconstructed from the old executable. Keep the current
   full-link fallback until a separate proof covers all layout, relocation,
   data and live code changes. Include dead-to-live transitions, last-row
   failure and damaged receipts. Never accept a mismatched object digest.
3. **Profile checked bodies and native slots.** Measure reusable dependency
   summaries and native code regeneration independently. Compare both
   successful and rejected edits with a clean build. Track peak memory
   alongside latency and preserve every ownership diagnostic.
4. **Measure before adding more IR scans.** Earlier profiling attributed
   about 33 ms to aggregate load splitting and 28 ms to range checks.
   Test cheap predicates inside existing scans. Preserve edge operands,
   unsigned bounds and back edges. Reject any change that regresses the
   verifier or cross-target fixed points.
