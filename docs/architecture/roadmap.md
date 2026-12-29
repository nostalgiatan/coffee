# Roadmap, decisions and handoffs

<a id="路线决策和交接"></a>
<a id="路线、决策和交接"></a>

[简体中文](roadmap.zh-CN.md) · [Architecture index](README.md) · [Validation](validation.md) · [Current status](../explanation/status.md)

Keep the baseline and measurement method with each experiment's results
when integrating a change. The roadmap tracks pending work, dependencies
and trade-offs. For the current design and early porting plan, see the
[architecture overview](../explanation/architecture.md).

<a id="产品阶段与编译器的关系"></a>

## Product phases and compiler work

The [Win64 host preview](../../coffee/platform/windows/README.md) includes
built-in PE linking, Tea lockfiles, builds and serial tests, LSP completion,
Winsock 2 and a standalone worker. Tests under Wine covered self-compilation
to COFF, C and Coffee hosts, and plugins that exit, crash or time out. The [v0.10.0 release](https://github.com/nostalgiatan/coffee/actions/runs/49186196182) ran
`smoke.cmd` on a Windows runner. Extend native coverage to paths, file
replacement and process cleanup. Evaluate sandbox permissions separately.

The [JIT and ecosystem roadmap](jit-ecosystem.md) describes use cases, API
boundaries and delivery criteria for the second and third phases. The
priority numbers below apply only to compiler work.

- In the second phase, JIT tests covered concurrent calls on a shared
  instance, batches on native threads in a statically linked host, process
  snapshot jobs and isolated calls from multithreaded hosts. Ordinary
  processes and sandboxed workers share named calls, entry point dependency
  analysis and the result protocol.
- The third phase covered the workflow from `tea init` through locking local
  dependencies, checking builds, formatting, running tests in parallel and
  rebuilding offline. [Tea](../reference/tea.md#版本与离线更新) can distribute
  source archives, check local versions and update dependencies.
  [cflsp](../../coffee/lsp/README.md) checks unsaved entry files and imported
  modules.
- [cfquery](../../apps/cfquery/README.md) runs queries on streaming JSONL data.
  [cfserver](../../apps/cfserver/README.md) serves HTTP on loopback.
  Both editions of Tea can bundle applications and local source dependencies
  with `tea pack --deps` and rebuild them after `tea unpack`.

<a id="当前工作"></a>

## Current work

### Stabilize the development SDK

Repeat the [0.12.1 SDK checks](../releases/v0.12.1.md) on each new build.
Test the [unpacked SDK](../../coffee/driver/tools/check-installed.sh) outside the checkout. Keep version reporting, project setup, diagnostics,
formatting, build publication and editor commands consistent. Match the
[portable library checks](../../coffee/tea/tests/check-host-cflib.sh)
on each supported host. Track native Windows and Mac runs separately
from cross compilation. Use the [same formatting checks](../../coffee/tea/tests/check-host-fmt.sh)
for project roots, directory filtering, links and filenames on all three hosts.
Verify `tea doctor` with the layout of each platform's SDK.

### Embedded JIT

Check the [runtime v2 migration](../reference/managed-runtime.md) with
matching compiler and host builds. Compare the first result and a full
traversal separately. Compiling each entry on demand can increase the
time and memory needed to visit every export.

### Warm builds and independent modules

[Declaration and body records](compilation-sessions.md#type-records) now
cover methods and implicit borrows. Each complete range can check a private
AST. The [IR input](../../coffee/ir/src/unit_input.cf) keeps unit symbols,
bindings and type IDs private. It borrows read-only syntax and address facts.
Check ownership separately
on every path that lacks a valid proof.

The compiler parses source fragments separately. [Linux build sessions](compilation-sessions.md)
reuse checked import ASTs for eligible edits. [Measured entry edits](performance-paths.md#local-work)
take 75.0 ms median in a session and 112.0 ms in a fresh process.
[IR scheduling](optimizer.md#stop-when-the-inputs-are-stable) skips stable
range facts and tracks users that can change. The driver checks source ranges and lowers indexed units. Return loans
invalidate reverse imports before inference, including recursive groups.
[Complete ranges](../../coffee/driver/src/module_environment.cf)
import private declarations and types. Each range collects exports locally. The driver publishes declarations
in source order. On Linux, [ownership workers](../../coffee/driver/src/module_loans.cf)
check private projections in parallel and publish return origins between rounds.
Global initializers retain program order. Each code unit has a generic instance index.
Track no-change latency separately from edits.

### Integrated work

[Modular bootstrap](modular-bootstrap.md) rebuilt the Linux compiler from
175 libraries and a manifest in the [December 2026 test](validation.md). The seed path
uses the modular compiler for the first whole-program build. Both source and source-free builds can replay
multiple layout-compatible edits in one pass. The public ABI separately
checks acyclic class layouts, borrowed fields and ownership of returned values.
The eight compiler packages are now acyclic even with cache keys and
native references included. A [checked component](modular-bootstrap.md#checked-imports) can now rebuild
with the rest of the project offline. The initial build still checks the program jointly. PE and Mach-O
now reuse verified native objects and images for closed applications.
The full linker also emits [Windows DLLs](../../coffee/ld/tests/pe-shared.md)
from one source or portable library. [Development builds](compilation-sessions.md#development-linking) can replay PE text or reuse Mach-O capacities.
Mach-O still rebuilds fixups and signatures. Provider deployment remains open.

The public profile checks mixed signed and unsigned 32-bit fields and a named shared integer
passed to a private specialization. Static clients now supply a checked
[release binding](../../coffee/ir/tests/portable-drop-plan.md) for an integer
field. An [imported owner](../reference/async.md#keeping-an-imported-owner-alive) can survive a suspension. General destructor bodies remain outside that profile.
For dynamic bindings, prove the provider stays alive through cancellation as well as normal completion.
Test a retired caller during replacement before enabling such exports.

The [performance investigations](performance-paths.md) pin each input revision.
The latest rounds use `ed1addd`. The [distribution graph](../../coffee/driver/tools/module_graph_distribution.md)
also works after removing all source files and local cache entries.
The [validation record](validation.md) lists the coverage and remaining gaps.

| Area | Verified | Next check |
|---|---|---|
| [Portable targets](../reference/portable-targets.md) | ARM64 PE, partial Mach-O links and 53 direct libSystem imports, Mac and Windows ARM64 tool objects, x86-64 QEMU boot and Wasm strings, buffers and integer imports. | Verify Mac imports under dyld, test FreeBSD ARM64 and RV64 startup, and package native tools. |
| Persistent HTTP | [cfserver](../../apps/cfserver/README.md) handles 32 peers and up to 100 ordered requests per connection. The stress client checks fragmented bodies, pipelining and explicit close. | Measure tail latency, throughput and memory with mixed client speeds. |
| Coroutines | [Generic owners](../../library/std/tests/test_async_borrow_generic.cf), [indexed loans](../../library/std/tests/test_async_index.cf) and [calls with a single proven return path](../../library/std/tests/test_async_projection.cf) can cross waits. [Stackless tasks](../reference/async.md) resume in nested branches, nonbinding `match` arms, while loops, integer ranges, `try` bodies and `except` handlers whose first wait is direct. Frames retain integers, booleans, strings and owners with nested resources, fixed array fields or typed buffers from constructors or factories. [Task groups](../reference/async.md#parent-owned-task-groups) cancel descendants on parent exit. | `with` can suspend for supported owner classes. Static clients can suspend with imported owners. Branches and loops with waits can replace a class owner. Check mixed container shapes and cancellation when changing frame storage. Check provider lifetime for dynamic calls and nested first waits in handlers. |
| Networking | Linux, Windows and Darwin adapters provide [scoped IPv6](../../library/std/tests/test_tcp_ipv6_scope.cf), [UDP](../../library/std/tests/test_udp_ipv6.cf) and [A and AAAA resolution](../../library/std/src/dns.cf). [HTTP clients and WebSocket server](../../library/std/README.md#tcp-and-http) have bounded framing. [TLS and HTTPS](../../library/tls/README.md) use an optional Linux dependency. | Exercise interoperability, measure slow-peer behavior and add a Windows TLS backend. |
| Recovery | Windows [tea recover](../reference/tea.md#tea-recover) checks both files before it repairs an interrupted update. | Test storage failures separately from process interruption. |
| LSP | [Workspace symbols, incremental changes, cancellation and refactoring](../../coffee/lsp/README.md) use open buffers and bounded workspace snapshots on Linux, macOS and Windows. Unopened indexed files can initiate reference searches and renames. Reference searches reuse unchanged disk importers across up to 32 targets within a shared byte budget. | Folder changes invalidate analysis while preserving open documents. Measure large renames across up to 64 roots. |
| Rule service | [cfrules](../../apps/cfrules/README.md) stages a trusted replacement on Linux and keeps the working version on failure. | Measure concurrent evaluations and reload latency. |

[Seven rounds on fixed sources](performance-paths.md#component-edits)
put a split entry edit at 103.9 ms with both tools. A helper edit fell
from 198.7 to 172.1 ms in module mode. The entry edit in the same rotation
rose from 193.1 to 199.0 ms. Next, separate the cost of sealing the view
from writing the manifest. The 100 ms target remains open for one-shot and provider edits. Keep the
[offline lexer and parser checks](../../coffee/driver/tools/check-component-edits.md)
and require clean equivalence before reducing any validation work.

The [optimizer study](optimizer.md) now covers forwarding, jump threading,
range facts, release walks and target lowering. [Escape analysis](../../coffee/ir/OPT_REENTRY.md)
now passes candidate information to the next optimizer run. Guard cross-library folding with binding
identity and caller invalidation tests.

[Four paired builds at `55015cf`](../explanation/performance.md#cfl2)
measured 162.5 ms per edit, 1.556 s per full build and 2.099 s with an
empty incremental cache. The [earlier profile experiment](../explanation/performance.md#profile-builds)
used different compiler sources. Recheck flattening on the same input before
changing the cache format. The targets remain 100 ms and 1 s.

On Linux, [Tea](../reference/tea.md#tea-jit) infers the compilation target
from the guest JIT executable when using `--runner`. The JIT detects its
own CPU at startup. [Cross gates](../../coffee/driver/tools/cross-gates.sh)
cover AArch64 and RV64 with a shared project and no explicit guest target.

[Profiles](../reference/profiles.md) use compile-time selection to remove
unused imports. Extend them beyond Linux after testing the host adapters.
[CFL2](cflib.md) unifies runtime modules and portable functions. The
portable ABI covers booleans, integer borrows, read-only lengths, fixed
arrays, transferred strings and nested classes. Private generic helpers can specialize to integers and booleans.
Linux pthread hosts and the threaded Mac and Windows ARM64 preview objects
can replace an owned module while its previous
generation and its transitive providers finish running. Tea can deploy mixed static and shared
dependencies on Linux x86-64, AArch64 and RV64. Deployment archives carry the checked program and direct providers. A typed callback field can implement a
shared interface requirement.
Next, extend the layout contract to replacing nested owners and user-defined destructors
and validate independent compiler libraries. Keep deployment identity separate
from the build lock. The Mac linker handles writable data and selected
fixed-signature imports. Extend
layout replay beyond ELF only after a per-format comparison with clean links.
Worker resource limits and host permissions need their own acceptance tests.

**Compiler priorities.** The measurements below come from the previous round
or earlier. The [single-process baseline](../explanation/performance.md) at
`dc27ead` recorded a 1.90 s full bootstrap, about 406 MiB peak memory for a
whole-program build, 4.83 s with an empty incremental cache, 430 ms with no
changes and 500 ms after editing the entry function. **Verify equivalent
behavior first. Track time, memory and output size separately.** A speedup
alone cannot establish correctness.

| Priority | Scope | Status | Criteria and next steps |
|---|---|---|---|
| 1 | Integrate file indexing, parser reuse and memory layout | Integrated and retested | Use one driver entry point and consistent rules for native builds, CFL2, objects, incremental builds and corpus checks. Preserve diagnostic locations. |
| 1 | Combine private object elimination and loop transformations | Integrated and retested | Keep both passes in the schedule. Check counterexamples, destructors, debug builds and different optimization levels. |
| 1 | Win64 entry ABI, Tea dependencies and the standard library | Integrated and retested | Retest COFF and project dependencies with the same compiler. Record Wine and physical Windows results separately. |
| 2 | Check the combined compiler for a bootstrap fixed point and repeatable measurements | Measured. Full builds still miss the time target. | The [validation record](validation.md) lists coverage, gaps and regressions. Near-term goals are under 100 ms for unchanged builds, under 200 MiB peak memory for full builds and a bootstrap close to 1 s. |
| 2 | Shared scalar backend for [LoongArch64, PPC64LE and MIPS64EL](targets.md) | Supports calls within a module and [restricted ELF objects](scalar-objects.md) | Coffee and LLD each linked 12 working examples. Test larger code layouts and call ranges before widening the object format. |
| 3 | Hot spots in full builds and individual components | [Integrated and retested](validation.md) | Dominance analysis, predecessor tables and instruction emission order now reuse upstream data. Profile repeated traversals within functions and the cost of remainders with constant divisors. |
| 3 | Module interfaces, stable symbols across files and dependencies | Reuses declaration locations, alias substitutions and return origins | Provide runnable positive and negative cases for every edit in the [invalidation matrix](dataflow.md). Editing a private function should avoid rebinding the entire graph. |
| 4 | Short-lived per-function ASTs, ownership results and parallel scheduling | Incremental builds can skip long function bodies. Lower receives address-taking information. | Compare control flow and cleanup with the existing implementation. Match single-process and multiprocess results and bound peak memory. |
| 4 | JIT, Tea, cfprof and the standard library | Integrated export index compression, JIT benchmarks, batched path resolution, a cache for sampled addresses and comparisons of raw JSON text | [Measurements](validation.md) cover CLI startup, computation and index size. Tests covered shared-instance calls and pure integer batches. Next, measure lock waits and tail latency at different concurrency levels. |
| 5 | Generate SSA directly for a syntax subset | Paused after an [isolated comparison](short-ast.md) | The subset covered only 0.095% of the bootstrap IR and gave no consistent build time improvement. Revisit when it can materially reduce AST allocation. |

Long-term targets guide experiment selection. Aim for a full bootstrap in
500–800 ms, a single-file edit in 20–50 ms, an unchanged build in 5–20 ms,
peak memory of 100–150 MiB and a static compiler no larger than 3 MiB.
Repeat measurements when the baseline or hardware changes. Keep these
targets separate from observed results.

<a id="集成后的优先级"></a>

## Priorities after integration

1. **Products.** The [Rust and Python bindings](../../coffee/jit/bindings/README.md)
   reuse the C host examples to test hot replacement, resource cleanup and
   both process modes. The [rule service](../../apps/cfrules/README.md)
   now tests hot replacement and recovery. Measure its tail latency under concurrent requests. The editor
   reuses [Tea’s dependency graph](../../coffee/tea/src/deps.cf) and the
   compiler front end. Tests and the JIT share native directory scanning.
   The language server now caches analysis results and import discovery.
   Windows Tea can lock, pack, unpack and update local dependencies. See
   [current work](#current-work) for the next measurements.
2. **Full builds.** [Dominance analysis](../../coffee/ir/src/opt_analysis.cf)
   and [block ordering](../../coffee/ir/src/opt_invert.cf) now require fewer
   traversals. [Range analysis](../../coffee/ir/src/opt_range.cf) reuses
   comparison operands across solver iterations. On `b548a63`, median times
   were 414 ms for IR optimization and 306.5 ms for lowering. Profile allocations and repeated scans within
   functions again. Keep comparisons across optimization levels and checks
   for back edges and reachability.
3. **Single edits.** [Segmented token caching](../../coffee/driver/INCREMENTAL.md#分段记号)
   and static relinking are integrated. After an entry function edit,
   flattening, renaming, front-end checks and linking took 60, 25, 26
   and 27.5 ms, respectively. Investigate reusing the declarations in each
   scope while preserving diagnostics for declaration order, shadowing,
   generics and changes to returned borrows.
4. **Generated code.** Short branches improved Collatz performance on
   x86-64 outside the sandbox. Squaring and taking the remainder in `acc`
   is still slower than in GCC and Clang. Investigate signed division by constants
   while preserving behavior for negative operands, extreme values, narrow
   integers and division by zero.

<a id="上一轮整编分段"></a>

### Previous full build breakdown

In four paired runs on identical `bccca0d` sources, full builds took
1.865 → 1.545 s and single edits took 235 → 215 ms. Native full builds
gained seven timing entries under the `object` total. The parser now
borrows the flattened text from the driver. Keep each round’s baseline
separate. A speedup ratio requires the same inputs throughout.

<a id="上一轮增量优化"></a>

### Previous incremental optimizations

After the [earlier integration](validation.md), the compiler could reuse
declaration locations and alias substitutions, skip long function bodies
in non-debug builds, use contiguous token ranges and replay static ELF layouts.
The [comparison on identical sources](../explanation/performance.md)
used `6754181`. For an entry function edit, median time was
660 → 340 ms, linking took 210 → 54 ms and peak RSS was 99.9 → 50.8 MiB.
Internal validation with no changes took 25 ms. Reusing declaration
locations helped module graphs with many aliases. An isolated comparison
on a graph with wildcard imports showed no speedup.

The plan then was to shorten scanning and front-end checks first.
Stage timings showed that IR optimization and lowering together accounted
for over half of a full build. The two efforts could proceed independently.

<a id="前一次集成"></a>

### Earlier integration

With `7799c01` as the common input, a cold cache build took 2.20 s, a
single edit took 400 ms and an internal cache hit took 21 ms. That round’s
tool compiled itself in 1.85 s. Flattening and linking accounted for about
half the time after a single edit. These results set the priorities for
module binding reuse and static relinking.

<a id="早期对照"></a>

### Early comparisons

The [2026-12-13 rerun](../explanation/performance.md) recorded 1.85 s for
whole-program self-compilation, 139.1 MiB peak memory, 2.42 s with a cold
cache, about 23 ms with no changes and 740 ms after an entry function edit.
Each of the last two cases linked at most once. Most of the difference
came from checking the entire graph and linking after manifest invalidation.
The old and new versions used different inputs.

A [borrow regression](../../coffee/driver/tests/test_incremental_semantics.cf)
showed that skipping checks based only on function signatures and inlining
thresholds could miss dangling references. The compiler now
[checks return origins per function](../../coffee/driver/INCREMENTAL.md#跨文件返回借用)
and propagates changes along call dependencies. On the same `7799c01`
input, the median for an entry function edit fell to 470 ms and cold cache
time rose to 2.56 s. Flattening and lowering each compilation unit became
the priorities.

Subsequent work shortened import scanning and restricted optimization of
external candidates to those reachable from the current unit. Alternating
runs against the original version reduced cold cache time from 2.46 s to
2.19 s and single-edit time from 740 ms to 410 ms. Full builds still took
about 1.8 s. After a single edit, flattening, renaming, front-end checks
and linking took 96, 67, 60 and 120 ms, respectively. The next step was to
reduce binding and linking work for unchanged modules. See the
[measurements on identical inputs](../explanation/performance.md).

<a id="七条工作线的初始证据"></a>

## Initial evidence from seven workstreams

On 2026-12-13, seven implementations started independently from `dc27ead`.
The table records the results at each handoff. **The experiments overlap.
Adding their gains or attributing them to a single compiler would be misleading.**

| Workstream | First results | What to check during integration |
|---|---|---|
| Module cache | Direct driver invocation on 111 source files. Median time with no changes was 439 → 23 ms. Across 21 runs of the new version, P95 was 24 ms. One entry function edit took 469 ms. | The isolated copy used a test entry point. Check for a cache hit before flattening at the production entry point. Track failed lookup candidates and verify the runtime, output and object files. Builds with dynamic linking or external libraries cannot reuse the entire build. |
| Parser reuse | Three paired bootstraps on identical inputs took 1.92 → 1.71 s. Peak memory was about 406 → 365 MiB. Parsing and renaming took 78 → 38 ms. | Both this work and the cache changes touch `flat.cf`. Preserve interpolation boundaries and original columns when appending JSON and number formatting declarations. The object stage took about 1.40 s and needed finer timing. |
| Memory | Once the new runtime took effect, peak memory in a single run fell from 405.55 to 172.22 MiB. The first two runs starting from the old seed still peaked at 406.57 and 303.75 MiB. | Check compact tokens and source storage, diagnostic windows, free ranges in the IR, the SSA parameter pool and release of large blocks together. Parser work also touches `diag_source.cf`. Update the runtime source and generated text together. |
| Escape analysis | Across six positive cases, static heap allocation sites fell from 7 to 0. One copy used a stack slot. | These counts measure allocation sites. Runtime allocation counts can differ. Keep counterexamples for escaping addresses, overlapping writes, unknown calls, debugger visibility and user-defined destructors. |
| Loops | Eight alternating pairs on a 640×640 integer matrix gave median wall times of 460 → 200 ms. The sample grew from 5160 to 5480 bytes. | Only specific static shapes qualify. Four-column unrolling and fusion still use scalar operations. Escape analysis also changes `modopt.cf`. Check leftover columns, fallback when inputs alias and register pressure. |
| Projects and standard library | 5 Tea tests, 7 standard library tests and 1 configuration example with three packages passed. The example printed `coffee:4096`. | Propagate package paths and `-I` ordering to builds, tests and the JIT. Keep test-only dependencies out of regular builds. The scope excluded remote package installation and version solving. |
| Windows | Under Wine 10, 191 PE programs and two focused programs passed. The new COFF assertion failed before the fix and passed after it. | The CRT also calls ordinary `main`, which must preserve Win64 nonvolatile registers. A normal exit alone misses this defect. Physical Windows machines, SEH and native Windows JIT execution were untested in that round. |

<a id="多线合并顺序"></a>

## Integration order

1. **Front end.** Align token and source storage first. Then connect every
   entry point that reuses the AST and add the build manifest last. Preserve
   the cache miss path and failure diagnostics. Compare the same source files
   under different search environments.
2. **Middle and back ends.** Review the order of call summaries, private
   storage elimination, loop fusion and vectorization in the same
   [module_opt](../../coffee/ir/src/modopt.cf). After each control flow
   change, check use counts, block parameters and invalidated analyses.
3. **Applications and platforms.** Validate the combined changes from both
   steps with a standard library configuration project and real PE binaries.
   Make the order of paths passed from the build tool to the driver observable.
   The target layer controls platform calling conventions.
4. **Combined validation.** Pin source and tool hashes before checking the
   bootstrap fixed point, running regression tests by layer and measuring
   performance. Compare the old and new compilers’ outputs on identical inputs.
   When a semantic optimization changes machine code, explain the expected
   difference and verify execution. Integrate only validated sources, tests,
   documentation and necessary seeds.

<a id="决策记录"></a>

## Decision log

| Date | Decision | Rationale | When to revisit |
|---|---|---|---|
| 2026-12-13 | Share the dominator tree within one iteration. Recompute it after changing edges or splitting out a preheader. | Changes to values alone preserve reachability, so several consumers can borrow the same table. | If a new transformation changes successors, edge counts or block numbering, invalidate the tree before the next read. |
| 2026-12-13 | Cache tokens with relative offsets only for lexically self-contained segments of flattened text. | Line continuations and indentation can cross segment boundaries. Concatenating tokens by file can change the result. | Reassess if conservative fallback is frequent or cold cache writes offset the gains. |
| 2026-12-13 | Build a declaration index for each type check and verify declaration tokens during lowering. | A local function can share a name with a top-level function and still require its own node. Looking up the symbol row avoids scanning the tree at each call. | The index lives for one check. Reusing storage across trees requires stable identities. |
| 2026-12-13 | Schedule work by data dependencies. Share results before adding parallelism. | Unchanged builds still spend substantial time repeating expansion and rewriting. More workers cannot eliminate that work. | New measurements show that linking or another stage now dominates serial work. |
| 2026-12-13 | First try shortening the lifetime of each function’s AST. Keep the type and ownership solvers. | The compiler revisits generic definitions. Loops and reference summaries require iterative analysis. Cleanup depends on the exit taken. | Direct generation for a restricted subset shows gains on real workloads that outweigh long-term maintenance and diagnostic costs. |
| 2026-12-13 | Share control flow facts while retaining separate ownership and SSA graphs for now. | The graphs differ in granularity. Lowering introduces temporaries, cleanup blocks and error edges. | A [controlled comparison](ownership.md) shows complete edge mapping and a substantial reduction in duplicate work. |
| 2026-12-13 | Keep the implementation and bootstrap in Coffee. Remove retired syntax. | The existing seed compiles the mainline sources. Transitional versions serve only to bootstrap new seeds. | If new syntax affects bootstrap, document the transition and remove temporary entry points once it is complete. |

<a id="每次交接更新哪些内容"></a>

## What to update at each handoff

Update the status in the relevant row and append a dated validation entry
with the baseline. Identify who produces the data, who consumes it, when it
becomes invalid and who releases it. List code entry points, minimal
counterexamples, reproduction commands, measurements, untested scenarios
and next steps. When rejecting an experiment, record the reason and close
the item so the original proposal alone cannot restart it.
