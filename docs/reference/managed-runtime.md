# Managed JIT and runtime CFLIB v2

This guide describes the threaded runtime in this checkout. The
[Win64 serial DLL](../../coffee/jit/README.md#building-and-checking-the-win64-jit-locally)
loads eagerly and has no managed owners or scopes. The measurements below
and the [tail latency study](dev2-tails.md) cover earlier development
builds. Use the revisions listed with each table when reproducing a result.

## Build and migration

Rebuild runtime libraries from source with a matching compiler. Unversioned
and v1 runtime files lack the dependency directory required by the loader.
The portable profile keeps its separate type and ownership rules. The C
calling convention and existing DLL ordinals stay the same.

For a plugin exporting `price(int, int) -> int`, keep the target in the
default filename and check the file you plan to distribute. The decoder
cannot resolve host imports or run the code.

```sh
coffee2 plugin.cf -j 1 --verify -O1 --target=x86_64-windows --emit-lib=runtime
coffee2 --check-lib plugin.runtime.x86_64-windows.cflib --target=x86_64-windows \
  --entry=price --signature='(i64,i64)->i64'
```

The [CLI](cli.md) can check entry signatures and features. Each runtime
image records the build features, debug and test flags, optimization level
and function directory. The managed loader copies the image into its own
snapshot, checks the full checksum and validates the target and directory.

Before compiling a selected body, the indexed loader checks its actual
call edges, signature, operand types and IR. A malformed body may go
undetected until that point. Run `--check-lib` to decode every body before
distribution. Copying, checking and indexing still take time proportional
to the file size.

## Entry-driven compilation

The requested entry determines which functions Coffee compiles. The native
backend uses statically typed IR. A type can select a checked ABI or rule
out an optimization, but it cannot identify a function on its own. This
path needs no interpreter, object-shape profiling, speculative typing or
deoptimization.

Use `cfjit_owner_new` on a threaded host, then `cfjit_load`. A managed
context never exposes an executable address. Ordinary raw-address contexts
and replacements finish generation before publication. A single-coordinator
build has no compiler worker.

1. The indexed path requires at least ten functions, a closed acyclic
   graph, supported scalar signatures and no program entry. A named call,
   binding or incoming import selects a root. The compiler decodes and
   compiles that root and the functions it can reach. Two roots may each
   get a copy of a shared helper without compiling its other callers.
   When linking a consumer, the loader materializes the provider exports
   it needs. Missing imports still fail the load.
2. Mixed modules use the full reader. For at least 128 functions, two or
   more eligible pure integer components may still defer code generation.
   Address-taken functions, state, unresolved effects and their connected
   components stay in the primary image. Programs, smaller mixed modules
   and generations beyond the 16 scheduler slots use eager generation.
3. The caller can compile the first requested unit immediately. By default,
   the scheduler spends no time on speculative work. To enable it, set
   `cfjit_owner_budget` to a cumulative limit of 0 through 1,048,576 units
   per generation. A worker can start after the first demand. Setting the
   budget to zero stops new speculative work once the current unit finishes.
   Demand takes priority over hot recompilation, which takes priority over
   speculative work.

   For independent indexed functions without caching or tier promotion,
   the scheduler can compile up to 32 consecutive roots together. A demand
   takes only adjacent requests already at the front of the queue. It
   never waits to fill a group or pulls in unrequested neighbors. A separate
   prefetch group spends one budget unit per root. If a group fails, the
   scheduler publishes none of it and retries each function separately.

   The scheduler remembers the last eight signed differences between
   foreground misses. Two complete repetitions of a pattern with one
   to four steps can guide prefetch. For example, calls to 10, 11, 18,
   19 and 26 suggest 27 then 34. Only a constant step of +1 or −1
   can guide a contiguous group. Otherwise the worker follows up to
   eight predictions, one root per compilation.
   It rechecks foreground demand, hot work and the remaining budget
   before each one. A new demand can change the prediction. The ordinary
   scan still covers gaps. Repeated calls to ready
   roots and background work do not train the predictor. The prediction
   spends only the existing speculative budget. With the default zero
   budget, it never starts a compilation.
4. A pure group with remaining local calls at level 1 or 2 becomes a
   candidate for level 3 after 64 checked calls into the group. Level 0
   stays unoptimized. A failed upgrade leaves the first mapping callable.
   Publication checks the live generation, symbol rows and addresses.
   Import dependencies prevent switching a provider under existing
   import slots. A successful promotion retains the previous mapping
   until retirement for already pinned callers. The IR can remain live
   while a unit remains eligible for promotion.
5. `cfjit_owner_progress` returns total groups, ready groups, published
   upgrades and failures. Four zeros mean eager generation. This call
   is a snapshot. Use `cfjit_owner_drain` to check retired pins.
   Replacements are prepared eagerly to validate and rebind all imports
   before publication. Close and unload cancel work and wait for the
   scheduler outside the registry lock. A busy result still requires
   callers or outstanding process jobs to finish.

Coffee separates lookup from materialization, following LLVM ORC's design,
while using its own IR and backends without an LLVM dependency. The static
compiler and runtime producer share an optimizer. Higher levels allow more
code growth for calls in loops. Level 3 can also inline larger straight-line
calls and try up to eight vector loop transformations. All transformations
must still pass the existing legality checks.

## Measuring and caching units

`cfjit_owner_metrics` returns eight counters in [header order](../../coffee/jit/include/cfjit.h).
Decoded and generated counts include repeated work. A cache hit still
decodes the selected IR. Read `cfjit_owner_cache_hits` separately.
`cfjit_owner_executable_bytes` includes RX page padding, stubs and
retained tiers. Total mapped bytes also include data and unused capacity.
Neither counter measures RSS.

A dense indexed module with no imports keeps a byte pool of exported
names. If its directory has no call edges, the reader expands only
the names selected for compilation. A live call absent from the
directory still fails validation. Other modules keep a separate source
name table.

Eligible independent modules can lend their initial IR reader to the
first cold compilation. After a single-root compilation the first
reader releases its storage. A second distinct cold root or a group
can retain scratch for subsequent misses. The runtime has 16 fixed
slots, indexed by generation.
An occupied slot makes a colliding generation use a private workspace.
The reader releases primary names, literals and object data before
reuse. Each unit refills the live IR columns and starts with a fresh
code generator. A failed compilation or oversized workspace drops the
slot. Retirement invalidates an active lease immediately and lets the
compiler release the storage when it returns. The last unit, unload
and close all release idle storage. Shared library finalization frees
the slot tables after all schedulers have joined.

After 16 independent indexed roots are ready, small single-root images
with only code can share a reservation of up to 16 pages within their
generation when the unit cache is off. Each slot starts writable and
becomes executable once. The runtime never reopens a published page for
writing. Queued roots compiled together can share a page directly.

When a reservation fills or the last group is ready, the managed runtime
can copy independent images into one fresh page. Each image must fit in
1/16 of a page and have no relocations. A group can contain up to 32
entries. The move preserves each entry's offset in its image. Under the registry
lock it checks the entire reservation, every generation, symbol ID,
module row and address. Multiple modules, active pins, readers or pending
edits can prevent the move. After sealing the new page the runtime updates
the rows and releases the old allocation. If a check, allocation or seal
fails, the original code stays live. A binding resolves the current row
at each use. A live scope keeps its address until the callback returns.
The last four reservations keep movement metadata. After a pin returns,
the next reservation boundary can retry a blocked move. Four complete
groups of 16 images can share one page if every image fits in 1/64 of
that page. Losing the metadata leaves the original mapping intact.
At shutdown the runtime scans between the lowest and highest published
slots. Linux and macOS combine exactly adjacent owned mappings.
Windows releases each allocation at its original address.

Linux POSIX hosts can set `CFJIT_UNIT_CACHE` to an absolute, trusted
directory owned by the current user with mode 0700. Trust every ancestor
as well. The cache stores a module snapshot and code-only images for
closed units, keyed by compiler build, module identity, unit, target,
optimization and tier. Missing or invalid records fall back to compilation.
Checksums detect damage and cannot authenticate native code. Disable the
cache by leaving the variable unset. Hosts manage disk retention.

## Calling from a host

Generate a typed Rust interface from explicit top-level `c def` declarations.

```sh
python3 -B coffee/jit/bindings/rust/generate.py plugin.cf exports.rs --entry price
```

```rust
// Include exports.rs in the host. Trust the module and its imports for all
// declared inputs, concurrency and normal return before constructing Exports.
let api = unsafe { Exports::from_module(&ctx, module) };
let result = api.price(7, 3)?;
let mut output = [0_i64; 2];
api.price_batch(&[[7, 3], [9, 4]], &mut output)?;
```

The generator accepts 0 to 8 i64 arguments or 0 to 4 f64 arguments.
The result must match the argument type. Generated methods pin the expected
generation and recheck the actual signature. In a loop, use `api.with_price`
or `cfjit_with_scope` to hold one pin across all calls.

Only the innermost C callback on the current thread can use its token.
Return normally across the ABI. The token expires when the callback returns.
Rust enforces this scope with a higher-ranked lifetime. Scoped batches need
disjoint input and output buffers.

The [C header](../../coffee/jit/include/cfjit.h) provides small callable
values for zero, one or two arguments of type `i64` or `f64`. Inside a
scope for a two-argument integer function, use
`cfjit_i64_binary fn = cfjit_i64_binary_from_scope(token);`.
Call `cfjit_i64_binary_call(fn, a, b, &out)` in C or `fn(a, b, &out)` in
[C++](../../coffee/jit/tests/embed_callable.cpp). Check the status before
reading `out`. Copies hold the same token and expire together on revocation
or callback return. Replacement keeps the pinned generation callable
until the callback finishes. [Rust](../../coffee/jit/bindings/rust/README.md#version-pinned-scopes)
provides a borrowed `Fn` for every supported arity.

The C and C++ helpers above use the existing vector calls and can link
against a v0.13.0 scope runtime. For a fixed signature, this checkout
also adds six optional exports, `cfjit_direct_i64_0` through
`cfjit_direct_i64_2` and their `f64` counterparts. For example,
`cfjit_direct_i64_2(token, a, b, &out)` passes both arguments by value
and returns a status. Read `out` only on success. These calls still
require a live scope. When loading a library dynamically, resolve the
symbol by name and fall back to the corresponding scope helper if absent.
`cfjit_caps()` has no flag for these exports.

For a zero-argument integer entry, a pure single block with only a
return of an integer literal lets the scope copy the value directly.
Even a call that always returns the same number must run once per row
if it has a side effect. Scope validity and argument checks apply to both.

When Coffee proves that a straight-line unary integer function computes an
affine transform, supported builds use SSE2 or AArch64 NEON and process the
tail with scalar instructions. Serial
named and bound maps reuse the proof under the original generation pin,
even when input and output coincide. Arbitrary filters do not qualify.

For a pure two-argument integer entry, Coffee can prove a single sum,
difference, product, bitwise AND, OR or XOR followed by an affine transform.
The threaded scope selects that operation once per batch. A single row may
write over either argument. Multiple rows require disjoint input and output.
The direct scalar gate keeps the same token, signature and reentry checks.
On Intel Macs it groups arithmetic and bitwise operations into small
selections to avoid a second indirect dispatch after thread-local lookup.
Entries without a proof still execute the pinned guest for every row.

To bind a fixed final integer argument, `cfjit_load_constant_i64` checks
the selected closure, replaces the last parameter with a constant,
verifies and optimizes it at level 3, then loads the reduced-arity module.
Use a free name in a managed owner. This is explicit specialization and
does not collect argument profiles. For a stable AOT provider and a
replaceable JIT plugin see the [hybrid example](../../coffee/jit/tools/hybrid/README.md).


* Bind integer entries once with `cfjit_bind_i64`. Store the opaque value
  with its owner. Rebind after a generation change. Same-generation hot
  upgrades preserve the row. A stale binding fails without writing the
  output. The binding holds no borrow or pin between calls.
* Prefer a column per call with `cfjit_map_bound_i64` or Rust's
  `map_into` family. Provide live buffers for the complete synchronous
  call. Parallel calls require proven pure entries. The native caller
  retains ownership and the runtime handles overlapping ranges.
* `cfjit_call_f64v` supports zero to four homogeneous double arguments
  returning a double on threaded builds. A mixed signature needs a typed
  adapter. The integer isolation protocol is unchanged.
* Never infer a transferable owner or a mutable borrow from an integer
  or pointer representation. Keep aggregates behind typed wrappers until
  a runtime contract specifies layout, lifetime and return convention.
* The Linux CLI's [CIM4 cache](../../coffee/jit/README.md) needs a trusted
  directory. The unit cache above is separate. Keep the owner
  alive if several calls will reuse the same module.

## Reproduction

Build the compiler and shared library for each revision separately. Use
the same Coffee source on both sides. Run the native tools under
[tools/perf](../../coffee/jit/tools/perf). `managed.py` checks publication,
cancellation, rollback, stale handles, hot upgrades and concurrent calls.
`demand.py` records 100 fresh owners per size. The second probe uses
separate owners to observe readiness and time calls after warmup.
A readiness poll can add up to one sleep plus OS scheduling latency.
The short hot loops include ctypes overhead. CPU counters cover the
entire process and can have coarse resolution on Windows. Linux's C
contention probe measures 100 rounds of 1,024 calls per reader, with
and without one concurrent replacement. The reported distribution is
across round averages. Paired native comparisons use ten alternating
pairs. Keep the independent runner results separate.

For a local report, unpack each of the eight runtime artifacts into a
directory named after the artifact. Pass their parent directory to
`python3 -B coffee/jit/tools/perf/report.py ROOT OUT BASE_SHA CANDIDATE_SHA`.
The tool rejects mismatched revisions, incomplete matrices and unexpected work counters.
The resource sampler records process-wide values at 64-cycle intervals
after 32 warmups. macOS reports peak RSS only. Linux heap counts include
allocator caches. A flat handle count does not establish leak freedom.

## Short-lived contexts and direct calls

These runs compare v0.13.0 (`1a56dc4`) with [`b9f40be`](https://github.com/nostalgiatan/coffee/commit/b9f40becf3e2df6be2b4df44f7cfeb011a6ac0e3).
The [Linux](https://github.com/nostalgiatan/coffee/actions/runs/52509631986),
[Windows](https://github.com/nostalgiatan/coffee/actions/runs/52509631937)
and [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52509631900)
jobs supply the samples. Only one Apple Silicon run was available for this review.

The [lifecycle probe](../../coffee/jit/tools/perf/demand.py) starts with a
512-function module in memory. It creates an owner, loads the module, calls
one entry by name and closes the owner. Times include the Python ctypes calls.
Each [round](../../coffee/jit/tools/perf/churn.py) alternates six fresh process
pairs. Pool the two batches of 100 measured cycles per process for each build
in `churn.jsonl` (1,200 samples per side). Use the median and nearest-rank P95
and P99. Each cell gives release → candidate in microseconds, then the change
relative to the release. Compare within each row.

| Platform · round | P50 (µs) | P95 (µs) | P99 (µs) |
| --- | ---: | ---: | ---: |
| Linux x64 · 1 | 335.85 → 263.03 (-21.7%) | 359.57 → 284.22 (-21.0%) | 369.69 → 296.57 (-19.8%) |
| Linux x64 · 2 | 362.44 → 295.91 (-18.4%) | 390.05 → 317.47 (-18.6%) | 414.74 → 331.44 (-20.1%) |
| Linux ARM64 · 1 | 446.36 → 331.73 (-25.7%) | 480.45 → 366.12 (-23.8%) | 491.03 → 375.22 (-23.6%) |
| Linux ARM64 · 2 | 440.48 → 328.13 (-25.5%) | 472.55 → 362.67 (-23.3%) | 482.74 → 374.31 (-22.5%) |
| macOS Intel · 1 | 769.41 → 675.13 (-12.3%) | 995.83 → 984.35 (-1.2%) | 1207.44 → 1402.96 (+16.2%) |
| macOS Intel · 2 | 519.54 → 469.68 (-9.6%) | 768.88 → 681.98 (-11.3%) | 855.24 → 904.49 (+5.8%) |
| macOS ARM64 · 1 | 365.00 → 306.12 (-16.1%) | 1007.83 → 766.08 (-24.0%) | 1250.88 → 1015.25 (-18.8%) |
| Windows x64 · 1 | 361.85 → 271.80 (-24.9%) | 500.00 → 391.90 (-21.6%) | 531.00 → 427.40 (-19.5%) |
| Windows x64 · 2 | 379.50 → 281.55 (-25.8%) | 499.90 → 392.30 (-21.5%) | 524.50 → 476.70 (-9.1%) |

Intel Mac P99 increased in both rounds despite lower medians. The size of
the change varied between runners. These measurements alone cannot identify
which part of the cycle caused the increase.

The [native host](../../coffee/jit/tools/perf/scope.c) separately times
4,096 calls per sample inside a live scope. The release uses the inline
`cfjit_scope_i64_2` adapter. The candidate uses `cfjit_direct_i64_2`.
For the Windows x64 `direct` rows in `callable.csv`, divide elapsed time by
4,096 before taking percentiles across [600 samples per build](../../coffee/jit/tools/perf/callable.py).
These percentiles describe batch averages. They exclude binding, opening
the scope and compiling the function.

| Windows x64 · round | P50 (ns/call) | P95 (ns/call) | P99 (ns/call) |
| --- | ---: | ---: | ---: |
| 1 | 9.497 → 4.077 | 11.108 → 4.077 | 17.261 → 6.836 |
| 2 | 9.497 → 4.077 | 9.644 → 6.177 | 14.771 → 6.689 |

## Public baseline for 0.13 development

Compare `0c67905` (A) and `ac9aa5b` (B) on two separate runners per target.
[Linux](https://github.com/nostalgiatan/coffee/actions/runs/52090376018),
[Windows](https://github.com/nostalgiatan/coffee/actions/runs/52090376088)
and [macOS](https://github.com/nostalgiatan/coffee/actions/runs/52090376022)
include the raw artifacts. See also the
[native JIT suite](https://github.com/nostalgiatan/coffee/actions/runs/52090376061)
and [full CI](https://github.com/nostalgiatan/coffee/actions/runs/52090390747).
The [earlier series](runtime-series.md) and [original Linux comparisons](runtime-linux.md)
have different endpoints. Do not compound percentages across jobs.

[Timings in ns](managed-timings.csv) give sample count and P50, P95, P99
for both revisions. Negative changes mean shorter times. A blank baseline
indicates a new API. Inspect both runs before drawing conclusions. Shared
runner scheduling affects tails, especially for background work.


### From ten to 100,000 exports

The [sparse matrix](managed-sparse.csv) runs both revisions with the same
source on each host. Each side uses its own compiler, format and native
library. The 18 cells use 1, 5 or all of 10 exports, 1, 10 or all of 100,
and 1, 10, 100 or all of 1,000, 10,000 and 100,000. Each cell has one
traversal per round. These are individual measurements, without percentile
estimates. Time begins with an in-memory module and a fresh owner.
The first call targets the last directory entry. No cache or speculative
budget is configured.

Every candidate cell must decode and generate exactly the number of
independent functions called. The 100,000 × 1 case produces one function
with zero completed speculative or hot units. The first table includes
both load and the first call. B call alone excludes load. RX is executable
capacity including page padding. B close follows that single result.

| Host and round | 100k × 1 A → B (ms) | B call alone (µs) | B RX (KiB) | B worker CPU (ns) | B close (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Linux x64 1 | 327.58 → 119.52 (-63.5%) | 311.88 | 4 | 0 | 1.68 |
| Linux x64 2 | 290.48 → 104.46 (-64.0%) | 175.52 | 4 | 0 | 3.74 |
| Windows x64 1 | 399.09 → 152.94 (-61.7%) | 276.90 | 4 | 0 | 5.58 |
| Windows x64 2 | 240.66 → 88.90 (-63.1%) | 181.60 | 4 | 0 | 3.52 |
| Mac arm64 1 | 527.50 → 134.56 (-74.5%) | 451.25 | 16 | 0 | 2.80 |
| Mac arm64 2 | 445.33 → 100.21 (-77.5%) | 316.42 | 16 | 0 | 1.47 |
| Mac x64 1 | 2047.33 → 274.91 (-86.6%) | 236.71 | 16 | 0 | 12.68 |
| Mac x64 2 | 3361.46 → 497.08 (-85.2%) | 302.28 | 16 | 0 | 14.63 |

For a full traversal, each cold request pays for code generation, image
protection and publication. A single independent function can still cost
one entire executable page. This is expensive for exhaustive demand.
Hosts that know the entire module is needed can warm it with a budget
after the first response, or use AOT for stable code. The measurements
below predate [serial page compaction](dev2-followup.md). A budget can
also group nearby independent roots during compilation.

| Host and round | 100k × all A → B through last call (ms) | A → B close (ms) | B RX (MiB) |
| --- | ---: | ---: | ---: |
| Linux x64 1 | 1080.72 → 2934.88 (+171.6%) | 24.24 → 14.34 (-40.8%) | 390.62 |
| Linux x64 2 | 955.54 → 2563.19 (+168.2%) | 51.28 → 32.94 (-35.8%) | 390.62 |
| Windows x64 1 | 1460.16 → 3857.69 (+164.2%) | 17.81 → 192.30 (+979.6%) | 390.62 |
| Windows x64 2 | 906.80 → 2338.55 (+157.9%) | 12.46 → 135.42 (+986.8%) | 390.62 |
| Mac arm64 1 | 1179.87 → 6081.32 (+415.4%) | 20.21 → 333.48 (+1550.2%) | 1562.50 |
| Mac arm64 2 | 1192.16 → 4289.59 (+259.8%) | 28.30 → 178.19 (+529.7%) | 1562.50 |
| Mac x64 1 | 3242.60 → 16619.55 (+412.5%) | 52.07 → 214.07 (+311.1%) | 1562.50 |
| Mac x64 2 | 3686.73 → 14043.46 (+280.9%) | 62.08 → 179.49 (+189.1%) | 1562.50 |

### Version-pinned FFI

[All scoped results](managed-scopes.csv) compare four paths in B for
0, 1, 4 and 8 arguments. Each sample averages 4,096 checked results.
The paths rotate within each of 100 samples. Times include acquisition
and release for a scope. Batch numbers are per element and describe
throughput. The unary function adds a constant, allowing a proven affine
batch transformation. No such assumption applies to arbitrary functions.

| Host and round | Named P50 (ns) | Bound P50 (ns) | Scope P50 / P95 / P99 (ns) | Scope vs named P50 | Batch P50 (ns/item) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Linux x64 1 | 89.145 | 61.172 | 5.771 / 7.480 / 7.963 | -93.5% | 0.253 |
| Linux x64 2 | 70.408 | 48.864 | 4.169 / 4.179 / 4.210 | -94.1% | 0.152 |
| Windows x64 1 | 194.629 | 161.523 | 10.498 / 18.311 / 18.726 | -94.6% | 0.366 |
| Windows x64 2 | 133.789 | 104.248 | 6.519 / 12.549 / 12.646 | -95.1% | 0.195 |
| Mac arm64 1 | 120.605 | 88.379 | 6.592 / 18.799 / 19.287 | -94.5% | 0.244 |
| Mac arm64 2 | 126.709 | 91.797 | 6.592 / 7.568 / 19.043 | -94.8% | 0.244 |
| Mac x64 1 | 418.457 | 330.688 | 36.743 / 48.828 / 96.191 | -91.2% | 0.977 |
| Mac x64 2 | 429.565 | 330.811 | 36.499 / 54.199 / 91.064 | -91.5% | 0.977 |

### Load through first result for 2,048 functions

Each triplet is P50 / P95 / P99 in milliseconds across 100 fresh owners.
The input is already in memory. Process launch, owner creation and
compilation from source are outside this interval.

| Host and round | A (ms) | B (ms) | P50 change |
| --- | ---: | ---: | ---: |
| Linux x64 1 | 5.811 / 6.005 / 6.053 | 1.725 / 1.924 / 1.961 | -70.3% |
| Linux x64 2 | 4.881 / 4.955 / 5.165 | 1.623 / 1.805 / 1.891 | -66.7% |
| Windows x64 1 | 7.102 / 8.734 / 8.928 | 2.567 / 3.271 / 3.613 | -63.9% |
| Windows x64 2 | 4.336 / 5.612 / 7.433 | 1.487 / 1.849 / 2.086 | -65.7% |
| Mac arm64 1 | 5.461 / 11.345 / 11.969 | 2.415 / 5.689 / 11.151 | -55.8% |
| Mac arm64 2 | 5.820 / 7.644 / 9.906 | 2.003 / 3.523 / 8.614 | -65.6% |
| Mac x64 1 | 15.434 / 18.385 / 18.876 | 3.529 / 3.913 / 4.003 | -77.1% |
| Mac x64 2 | 16.230 / 62.293 / 87.444 | 3.446 / 4.030 / 4.143 | -78.8% |

### Where the work moves

For the same size, cells show P50 from A to B. First call excludes
load. All ready includes load and the first call in a separate owner.
Steady close runs after all groups have published. A fills groups of up to 16 components
automatically. B sets a full budget only on the readiness probe after
the first call, with up to 32 eligible roots per speculative image. The
first-result probe closes without requesting that work. Reuse owners
across requests.

| Host and round | First call (µs) | Early close (µs) | All ready (ms) | Steady close (µs) |
| --- | ---: | ---: | ---: | ---: |
| Linux x64 1 | 165.61 → 57.59 (-65.2%) | 226.61 → 49.42 (-78.2%) | 19.10 → 16.55 (-13.3%) | 463.73 → 87.19 (-81.2%) |
| Linux x64 2 | 118.47 → 36.05 (-69.6%) | 329.66 → 103.56 (-68.6%) | 15.72 → 13.24 (-15.8%) | 951.24 → 173.65 (-81.7%) |
| Windows x64 1 | 232.45 → 73.85 (-68.2%) | 320.50 → 170.75 (-46.7%) | 27.85 → 23.39 (-16.0%) | 525.15 → 346.65 (-34.0%) |
| Windows x64 2 | 119.10 → 33.85 (-71.6%) | 100.95 → 93.90 (-7.0%) | 17.30 → 15.17 (-12.3%) | 320.25 → 209.00 (-34.7%) |
| Mac arm64 1 | 167.88 → 114.06 (-32.1%) | 330.65 → 79.15 (-76.1%) | 20.62 → 22.75 (+10.3%) | 373.08 → 169.65 (-54.5%) |
| Mac arm64 2 | 192.06 → 72.94 (-62.0%) | 180.04 → 50.73 (-71.8%) | 16.78 → 14.63 (-12.8%) | 315.23 → 128.21 (-59.3%) |
| Mac x64 1 | 440.94 → 181.91 (-58.7%) | 1327.56 → 94.36 (-92.9%) | 55.08 → 39.81 (-27.7%) | 887.69 → 234.96 (-73.5%) |
| Mac x64 2 | 462.15 → 178.00 (-61.5%) | 1619.18 → 92.68 (-94.3%) | 61.03 → 39.35 (-35.5%) | 952.76 → 232.62 (-75.6%) |

### Linux host and FFI

P50 from A to B. The binding rows compare A by name to B by binding
with one integer argument. The four-reader rows report elapsed time
divided by total calls. The shared registry still serializes reservation
and release. A binding saves name lookup, with validation on every call.
Replacing the generation may also require rebinding.

The 128-export load and close row excludes the 128 intervening calls.
B generates code during those calls, so the row cannot establish a
speedup for using all exports. The dynamic cycle includes opening the
library, resolving symbols, creating the owner, loading, first result,
close and library unload. It excludes the steady loop.

| Metric | Round 1 | Round 2 |
| --- | ---: | ---: |
| Compiler sample (ms) | 7.11 → 7.12 (+0.1%) | 6.54 → 6.59 (+0.8%) |
| Complete dynamic cycle (µs) | 459.53 → 482.58 (+5.0%) | 412.46 → 436.07 (+5.7%) |
| Dynamic to first result (µs) | 437.29 → 458.46 (+4.8%) | 363.79 → 383.64 (+5.5%) |
| Host to result (ms) | 1.72 → 1.78 (+3.1%) | 1.82 → 1.91 (+5.1%) |
| TCP first call (µs) | 39.29 → 38.55 (-1.9%) | 48.07 → 44.87 (-6.6%) |
| TCP steady call (µs) | 12.50 → 12.47 (-0.2%) | 22.78 → 22.58 (-0.9%) |
| 128 exports load and close (µs) | 490.74 → 225.55 (-54.0%) | 426.87 → 210.99 (-50.6%) |
| 128 exports close (µs) | 28.41 → 28.59 (+0.7%) | 43.47 → 46.59 (+7.2%) |
| Rust named call (ns) | 106.66 → 86.87 (-18.6%) | 94.56 → 70.70 (-25.2%) |
| Rust map 64K (µs) | 69.64 → 14.30 (-79.5%) | 102.58 → 9.01 (-91.2%) |
| 1 threads, stable, named (ns) | 136.41 → 137.88 (+1.1%) | 109.14 → 108.41 (-0.7%) |
| 1 threads, stable, bound (ns) | 136.41 → 110.06 (-19.3%) | 109.14 → 86.68 (-20.6%) |
| 4 threads, stable, named (ns) | 556.94 → 560.95 (+0.7%) | 299.62 → 295.50 (-1.4%) |
| 4 threads, stable, bound (ns) | 556.94 → 463.17 (-16.8%) | 299.62 → 219.08 (-26.9%) |
| 4 threads, replace, named (ns) | 566.93 → 556.24 (-1.9%) | 322.77 → 305.02 (-5.5%) |
| 4 threads, replace, bound (ns) | 566.93 → 435.95 (-23.1%) | 322.77 → 229.20 (-29.0%) |

### Cold FFI and launch

Each revision runs the same integer formula in 120 new processes per
engine. The first call clock starts after preparing the guest and resolving
symbols. It includes timer overhead and checked dispatch for the JIT.
Columns for Clang and AOT show B P50. The final column includes process
launch and preparation. See the timings CSV for tails and baseline values.

| Host and round | Clang first (ns) | AOT first (ns) | JIT first A → B (ns) | JIT launch to result A → B (ms) |
| --- | ---: | ---: | ---: | ---: |
| Linux x64 1 | 43.0 | 52.0 | 1213.50 → 1218.00 (+0.4%) | 0.57 → 0.57 (+0.9%) |
| Linux x64 2 | 30.0 | 50.0 | 981.00 → 1032.00 (+5.2%) | 0.62 → 0.63 (+1.9%) |
| Windows x64 1 | 1300.0 | 1500.0 | 5800.00 → 4500.00 (-22.4%) | 5.19 → 5.25 (+1.1%) |
| Windows x64 2 | 900.0 | 900.0 | 4300.00 → 3200.00 (-25.6%) | 3.47 → 3.47 (+0.1%) |
| Mac arm64 1 | 250.0 | 250.0 | 5625.00 → 5583.50 (-0.7%) | 5.38 → 4.95 (-7.9%) |
| Mac arm64 2 | 250.0 | 250.0 | 4792.00 → 4916.00 (+2.6%) | 3.37 → 4.09 (+21.2%) |
| Mac x64 1 | 376.0 | 382.5 | 10321.50 → 11062.00 (+7.2%) | 9.59 → 9.65 (+0.6%) |
| Mac x64 2 | 320.5 | 325.0 | 9984.50 → 11310.50 (+13.3%) | 9.12 → 9.67 (+6.0%) |

### Matched column filter

Candidate P50 in µs per 65,536-row batch. The same filter and sum
run on the same generated inputs. The last column compares JIT B to
JIT A. The CSV also contains branch, sorted and mixed workloads.

| Host and round | Clang C | Coffee AOT | Coffee JIT | JIT P50 change |
| --- | ---: | ---: | ---: | ---: |
| Linux x64 1 | 182.71 | 261.04 | 235.88 | +0.0% |
| Linux x64 2 | 180.75 | 213.08 | 202.07 | -0.9% |
| Windows x64 1 | 255.05 | 288.80 | 281.80 | -1.8% |
| Windows x64 2 | 199.30 | 228.40 | 212.90 | +0.6% |
| Mac arm64 1 | 214.65 | 219.81 | 227.44 | +0.4% |
| Mac arm64 2 | 208.88 | 216.54 | 222.46 | -0.3% |
| Mac x64 1 | 236.77 | 278.89 | 292.89 | +0.0% |
| Mac x64 2 | 233.82 | 277.38 | 291.45 | +0.9% |

### Resource observations

[Raw counters](managed-resources.csv) include both revisions. Each cycle
loads 512 functions, calls one and closes immediately. CPU is process time
in ms over 512 measured cycles after warmup. Other columns are B's final
minus initial values. Windows counts handles, Unix counts descriptors.
macOS exposes peak RSS here. Linux checks the current thread's children
at sample boundaries. The measurements cannot rule out long-term growth.

| Host and round | CPU A → B (ms) | FD or handle change | RSS change (KiB) | Linux heap change (bytes) |
| --- | ---: | ---: | ---: | ---: |
| Linux x64 1 | 776.6 → 236.9 | 0 | 152 | 7696 |
| Linux x64 2 | 674.0 → 237.4 | 0 | 140 | 9168 |
| Windows x64 1 | 1046.9 → 312.5 | 0 | 136 | — |
| Windows x64 2 | 640.6 → 234.4 | 0 | 736 | — |
| Mac arm64 1 | 975.5 → 392.5 | 0 | 0 peak | — |
| Mac arm64 2 | 844.9 → 264.8 | 0 | 0 peak | — |
| Mac x64 1 | 1970.2 → 607.9 | 0 | 0 peak | — |
| Mac x64 2 | 2235.4 → 590.7 | 0 | 0 peak | — |

### Correctness, resource checks and remaining costs

The [stage test log](https://github.com/nostalgiatan/coffee/actions/runs/52090390747/job/161067587946)
records 710 passing tests in the non-Cargo test summaries and 27 passing
Rust tests including the compile-fail lifetime example. The modular
bootstrap reaches a fixed point. The Linux comparisons check the candidate
against both committed seeds, verify cache recovery and exact input
identity, and exercise ownership, worker failures, timeouts, graph
replacement, hot upgrades and hybrid AOT/JIT calls. Native probes compare
scalar and batch results for signed integer extremes, overlapping ranges
and odd tails. Both Linux library reload tests reported 22,016 live heap
bytes before and after 512 reloads. Both Windows DLL probes reported
unchanged heap usage after 256 reloads with 8,192 registrations.

An additional [local Windows soak](managed-soak.csv) used the MSVC DLL
built from `ac9aa5b` with the self-hosted v2 compiler. Four fresh Python
processes ran 13 phases of 16,384 measured cycles after 512 warmups per
phase. Each cycle loaded 512 independent exports in memory, called
`(cycle * 317) % 512` and checked the result for input −11. The first two
runs compared repeated unload on one owner with fresh owners. Every
sixteenth iteration granted a budget of 32 and every second grant was
immediately cancelled. Run three used fresh owners and four such prefetch
phases between two zero-budget controls. Run four used only zero-budget
controls. The records include cumulative process CPU in ns, process-wide
memory in bytes and handle counts, every 1,024 cycles. Idle suffixes give
additional sleep time in seconds.

Across 212,992 measured cycles, handles went from 150 to 151 in each
process, including the zero-budget run. The extra handle remained after
idle sampling in runs 2 through 4. Its source is unresolved. No further growth
was observed. Sampled RSS ranged from 22.75 to 24.55 MiB and private bytes
from 12.53 to 14.64 MiB. These finite samples do not prove leak freedom.

The [iteration data](managed-iterations.csv) keep individual revisions
and runner pairs separate. Each row links back to its run number and
records A and B with the same baseline, `0c67905`. Compare within a row.
The four evaluated revisions were `e11b4e2` (RX accounting and indexed
calls), `e960d79` (adjacent release and NEON), `c9abafb` (grouped prefetch)
and `ac9aa5b` (serial map vectorization).

The first indexed implementation gave each independent entry its own
mapping, even during explicit warmup. This increased the time to compile
all entries and to shut down. Releasing adjacent POSIX mappings together
and grouping prefetches reduce those costs. Without a budget, visiting
every entry on demand still requires many small compilations and mappings.
Sparse calls keep only the native pages they need.

On Linux, opening the library through the first result and shutdown
took 5.0% and 5.7% longer in the final two runs. The full host startup
also took 3.1% and 5.1% longer. Keep a long-lived owner, measure the host
boundary separately and reserve eager deployment for predictable dense use.
The 64K Rust map benefits from a proven affine loop. General JIT filter
times changed by less than 1% on Linux and still trail Clang. Serial
maps with shifted overlap use memmove order. Multiple workers keep the
staged result and existing start-failure contract.
