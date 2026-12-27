# How Coffee schedules optimizer passes

[Architecture](README.md) · [简体中文](optimizer.zh-CN.md) · [Validation](validation.md) · [Edit latency](performance-paths.md)

## Stop when the inputs are stable

* [Constant propagation](../../coffee/ir/tests/test_opt_work_sparse.cf)
  counts every operand against the budget. Only producers that could
  become constant need reverse links to foldable users. A call result
  still blocks folding. On an 85-step reverse chain, 84 links covered
  170 nonconstant uses and preserved all 85 folds.
* [Dead code](../../coffee/ir/tests/test_cfg_cascade.cf) can lose its last
  use after the scan has passed its block. The optimizer unlinks the
  removable producer and uses its next pointer to push it onto a stack.
  On a synthetic chain of 128 blocks, cleanup took two rounds instead of 129.
* [Range analysis](../../coffee/ir/tests/test_opt_range_prefix.cf) scans the
  stable prefix of reverse postorder once. The first target of a non-forward
  edge ends that prefix, including when the edge is a self-loop. Later
  rounds revisit the suffix and implicit fact users. Visits to plan entries
  fell to 8,676 from 51,596 in the long-prefix test. Small functions keep
  the existing solver.

These counts describe separate synthetic inputs. [End-to-end timings](performance-paths.md#module-trees)
include the front end and code generation.

## Propagating constants to earlier users

The [scheduler](../../coffee/ir/src/opt.cf) keeps the forward scan and the
three-round limit. A successful fold can leave constant inputs in blocks
already visited. If a multi-block function has at least 256 linked
instructions and a later producer or a non-entry block parameter, build a
[reverse-use index](../../coffee/ir/src/opt_work.cf) for this round only.
Skip it without a fold. Each newly constant value wakes its users in
stable order. Count repeated operands separately. Forward a block parameter
only if all live non-self inputs agree on width and value and there is
at least one such input. Calls are endpoints.

The index allows up to 65,536 instruction rows, 65,536 edges and 131,072
pool slots. A budget exit leaves the regular passes and cleanup enabled.
No queue survives a graph rewrite. The [differential check](../../coffee/ir/tests/test_opt_schedule_diff.cf)
runs both schedules. [Boundary cases](../../coffee/ir/tests/test_opt_work.cf)
also check the shared signed division helper. It handles the minimum
signed integer without negating it. Division by zero and signed division
overflow remain excluded from folding.

In an isolated scheduling experiment, 31 paired samples on a mixed-order
chain took 158.52 µs with scans and 125.09 µs with the queue (medians).
A fully reversed chain took **90.17 → 129.08 µs** and folded 82 more
operations. This measures optimizer work only. Use [whole-build timings](performance-paths.md#warm-sessions)
to judge the cost on the compiler.

## Combining optimizations without another whole-function pass

Use [the combined program](../../coffee/ir/tests/test_component_pipeline.cf)
to check rejected packets, signed arithmetic, unsigned fields and exactly
one release per owner. The [cross-target script](../../coffee/driver/tools/check-optimizer.sh)
runs the program at two optimization levels on three architectures.
Each transformation has a narrower regression beside it.

| Stage | Work avoided | Condition that matters |
| --- | --- | --- |
| [CSE](../../coffee/ir/tests/test_opt_cse_bounds.cf) | Skip a dominator walk for a fresh unsigned comparison with a dynamic limit. | Resolve forwarding first. Nonlocal predicates still need the exact-match check. |
| [Range analysis](../../coffee/ir/tests/test_opt_range_adjacent.cf) | Prove adjacent forward checks in either order. | Require the guarded edge, unique intervening predecessors, a lower bound and an exact unit step. Keep the check on a bypass. |
| [Ownership](../../coffee/ir/tests/test_opt_string_move.cf) | Return an existing string through a shared cleanup block. | Both arms must reach the matching plain release and return without other effects or aliases. |
| [Vectorization](../../coffee/driver/tests/test_vector_invariant_fill.cf) | Broadcast the same narrow value for repeated stores. | The value must already be available outside the loop. Keep scalar fallback and tail handling. |
| [x86-64](../../coffee/ir/tests/test_x86_scalar_store.cf) | Fold a slot offset and store an immediate at the actual field width. | Check displacement and representability. Preserve the bytes on either side. |
| [AArch64](../../coffee/ir/tests/test_a64_mask_run.cf) | Replace an exact low mask with zero extension. | Check the complete 8, 16 or 32-bit mask and keep other high bits intact. |
| [RV64](../../coffee/ir/tests/test_rv_const_bin.cf) | Use small immediates and shifts for arithmetic and indexed addresses. | Preserve operand order for subtraction and require Zba for scaled adds. |

Two independent CSE studies found the same impossible proof. The
implementation tests the resolved limit once. If `implies_ult` learns
how to prove dynamic limits, update the caller's filter in the same change.
The time saved here cannot be added to the other local measurements.
See the [integrated comparison](performance-paths.md#component-edits).

## What the optimizer can prove after lowering

* [Store forwarding](../../coffee/ir/tests/test_opt_cse_width_run.cf)
  requires the same address and the same I8, I16, I32 or I64 representation.
  Keep truncation at the store and extension at the use. An intervening
  write, mismatched width or effect invalidates the candidate.
* [Forward windows](../../coffee/ir/tests/test_opt_range_window.cf) can
  use `i - k` when entry and induction establish the lower bound and the
  loop checks the upper bound against the same length. [Constant fills](../../coffee/driver/tests/test_vector_fill.cf)
  also recognize narrow constants after folding removes the truncation.
  Memory order, the tail and the guard still matter.
* [Clone elimination](../../coffee/ir/tests/test_opt_diamond_move.cf)
  can follow one arm straight to the common free. The private allocation,
  identical cleanup and absence of escaping uses still need proof.
  [Snapshot tests](../../coffee/ir/tests/test_snapshot_pipeline.cf)
  compare the observed drop count through rejection and early return.
* The selectors consume these values differently. Check [narrow loads and
  register compares](../../coffee/ir/tests/test_x86_narrow_regs_run.cf)
  on x86-64, [aggregate addresses](../../coffee/ir/tests/test_a64_aggregate_base_run.cf)
  on AArch64 and [frame offsets](../../coffee/ir/tests/test_rv_frame_addr.cf)
  on RV64. Run [the combined gate](../../coffee/driver/tools/check-optimizer.sh)
  at both optimization levels before attributing a change to one pass.

## Sharing work without widening the proof

Follow a value through the pipeline before scheduling another full pass.
Each row gives a handoff and one reason to abandon it. These checks
apply to the IR actually reaching the consumer.

| Producer and consumer | Reuse | Stop condition |
| --- | --- | --- |
| [Store and load](../../coffee/ir/tests/test_opt_cse.cf) | Forward the last defined I64 value at the same resolved address, including through an empty block with a single incoming edge. Keep the store. | A different store, an effect, a join or a representation change ends the proof. |
| [CSE and reverse traversal](../../coffee/ir/tests/test_opt_range_reverse.cf) | Start with the length. The guard proves `i >= k` for a positive constant stride. Use the same SSA value `i - k` for the index and the next counter, so `0 <= i - k < i <= length`. | Retain the zero-trip guard. Extra entries, unsigned tests or a different update keep the bounds check. |
| [Range and vector entry](../../coffee/driver/tests/test_vector_fixed_window.cf) | Fold a fixed start and offset into the endpoint guard after the single-stream check. | Keep the dynamic guard for an unknown start. The alias and recurrence checks still apply. |
| [Inlining and ownership](../../coffee/ir/tests/test_opt_diamond_move.cf) | A private last clone can become a move if both straight-line branches rejoin at the matching plain free. | A hook, escaping reference, size change, additional predecessor or effect on either path keeps the copy. |
| [Borrow and cleanup](../../coffee/ir/tests/test_borrow_pipeline.cf) | A failed read must destroy its local probe and preserve the caller's owner. | Check observable drop order on success and failure after combining the passes. |

The [x86-64 selector](../../coffee/ir/tests/test_x86_branch_flags.cf)
retains a shared comparison's boolean and reuses its flags only at an
adjacent branch with a register home outside the sandbox.
[AArch64](../../coffee/ir/tests/test_a64_divrem_run.cf) feeds resident
64-bit inputs directly to DIV and MSUB. The intermediate quotient stays
in X11 to keep both operands available. [RV64](../../coffee/ir/tests/test_rv_const_width.cf)
materializes narrow constants at the required width and preserves sign
extension where required.

For the next iteration, measure which functions gain a matching value
after inlining, CSE or branch simplification. Revisit a function once
when a changed operand or edge exposes a candidate. Rebuild predecessor
facts after edge changes. Compare operation counts, wall time and output
against the existing fixed-point driver before enabling that schedule.
[Check the interactions](../../coffee/driver/tools/check-optimizer.sh)
on all three architectures.

## Optimizing across passes and library boundaries

The combined [execution gate](../../coffee/driver/tools/check-optimizer.sh)
exercises ordinary and suspended owners alongside target-specific tests.

| Where | Reused information | Limit |
| --- | --- | --- |
| [Inlining](../../coffee/ir/src/modopt.cf) | Cache size and direct recursion per function in one selection. | Invalidate the saved row after rewriting it. Check caller identity and signature at each site. |
| [Load elimination](../../coffee/ir/src/opt_cse.cf) | A mask can skip a scan for an absent address. | A positive bit can be a collision. Always compare the address and representation. |
| [Bounds checks](../../coffee/ir/tests/test_opt_range_counter.cf) | Prove a nonnegative signed counter with one guarded unit increment. | A non-strict bound, another incoming edge or a larger stride can invalidate the proof. |
| [Clone elimination](../../coffee/ir/tests/test_opt_inline_move.cf) | Follow independent scalar field edits exposed by inlining. | Escaping fields and observable aliases still require the original semantics. |
| [Vectorization](../../coffee/driver/tests/test_vector_offset_float.cf) | Reuse the exact endpoint guard for an offset floating-point stream. | A single destination, no recurrence and the original operation order are required. |
| [Portable exits](../../coffee/ir/tests/test_portable_cleanup.cf) | Join repeated cleanup after verifying which parameter each path returns. | Keep reverse drop order and preserve the result even when an argument receives no drop. |

The x86-64 selector can turn an adjacent one-use integer AND and comparison
against zero into TEST. AArch64 can store integer zero from the zero
register. RV64 can use an already zero-extended narrow load. The
[measurements](performance-paths.md#frame-edits) separate code size,
compilation cost and invocation time.

A change to an operand, a control-flow edge and a memory effect each
invalidate different facts. Coffee shares an analysis only while those
facts hold. The twenty experiments below tested where work can move
across a pass boundary, where a second walk can be avoided and where a
shorter instruction sequence hurts throughput.

## Scheduling work between passes

[Run the joint gate](../../coffee/driver/tools/check-optimizer.sh) on a
Linux x86-64 host with AArch64 and RV64 QEMU. It compiles the same
resource client at both optimization levels, then exercises ownership,
control flow and the target-specific instructions in the resulting code.

| Stage | Work shared or removed | Invariant checked |
| --- | --- | --- |
| [Escape analysis](../../coffee/ir/src/modopt.cf) | Resume from the first allocation instead of counting every candidate first. | Later uses and escapes still participate. |
| [Local promotion](../../coffee/ir/src/opt_own.cf) | Record local address chains, then close each candidate at its unique direct free. | A second use, call, edge, escaping value or late store disqualifies it. |
| [Value numbering](../../coffee/ir/src/opt_cse.cf) | Reduce the base-31 expression key once for bounded inputs. | Wide or negative metadata uses the reference hash. A hash match still needs equality and dominance. |
| [Ranges](../../coffee/ir/src/opt_range.cf) | A stable join skips widening. Narrow only when the last unchanged pass hid a tighter range. | A moving loop still observes the widening budget. |
| [Vector stores](../../coffee/ir/src/opt_vector.cf) | Admit narrow offset loops when truncation preserves the low bits. | Retain the single-pointer and dependence guards. |
| Instruction selection | Fold adjacent x86 loads into immediate comparisons, remove redundant AArch64 shift moves and fold signed RV64 boundaries. | Preserve operand widths, immediate limits, fallthrough and the x86 sandbox path. |

In isolated probes on `1e07f45`, range scans across 13 cases fell from
65 to 43. All 7,392 loop combinations agreed, including 3,715 rewrites.
Local promotion used 166 scratch integers instead of 332 on nine functions
with identical resulting IR. A key-by-key comparison matched 284,748
CSE hashes. The synthetic CSE walk fell from 121–122 to 74–75 ms of user
CPU in two samples per build. These measurements describe the probes.
The [integrated measurements](performance-paths.md#release-edits) show
overlapping whole-build times.

Keep optimization work close to the pass that invalidates its inputs.
A release binding is an observable call before child cleanup. The
[drop pipeline](../../coffee/ir/tests/test_drop_pipeline.cf) tests order
across inlining, early exits and targets. Forwarded owners must stay live.

## Interactions in the modular compiler

Only the code inside an emitted unit is available for optimization.
With [function units](modular-bootstrap.md#function-units), moving a small
definition out of a caller trades an inlining opportunity for a smaller
rebuild. Inside each remaining function the following passes share work.

| Boundary | Reused work | When to stop |
| --- | --- | --- |
| Jump threading → range analysis | Reuse the dominator graph even after an unsuccessful parameter extension. Skip forward edges when looking for backedges. Cache the nearest dominating comparison in reverse postorder. | Any redirect dirties the graph even when counts stay constant. Only cache the location of a comparison. Bounds can change every iteration. |
| Forwarding → CSE | Read a load's first forwarding link directly. Compare canonical operands with the stored triple before normalizing it again. | Follow aliases and normalize commuted operands on mismatch. Writes and calls still invalidate load facts. |
| Ownership → escape analysis | Walk releases to find same-block single-use allocations. After checking all unresolved drops, remove frees for every promoted root in one walk. | An escaping pointer, an unresolved drop or a use outside the live interval blocks promotion. |
| Hoisting → vectorization → late strength reduction | Match one in-place 64-bit stream with a loop-invariant offset while the index is visible. | Require one store and one matching endpoint guard. Bail out on shifted pairs, reductions or extra induction variables. |
| Register homes → instruction selection | x86-64 compares low bytes and words to immediates. AArch64 reads a resident boolean directly. RV64 folds signed 12-bit immediates into selected materialized comparisons. | Preserve operand width, predicate and live registers. Keep the existing sandbox and fused-branch paths. |

Isolated counters on the `e62a873` compiler input distinguish avoided work
from elapsed time. Jump threading saved 97 dominator builds at strength 5
and 156 at strength 7. The default made no extension queries. CSE rebuilt
10,189 stored keys instead of 23,460 and retained all 22,746 pure and
5,581 load substitutions. Batched escape cleanup reduced instruction visits
from 62,660 to 39,670 with the same 457 deletions.

The [combined gate](../../coffee/driver/tools/check-optimizer.sh) runs at
`-O0` and `-O1` on three architectures. It checks mixed-width CFL2 fields,
[cleanup on loop exits](../../coffee/ir/tests/test_combined_ownership.cf)
and the target-specific comparisons. Use [paired wall times](performance-paths.md#entry-functions)
for end-to-end conclusions. The counter reductions overlap.

## One function through the pipeline

```text
SSA construction and block parameter simplification
  ↓
module call order → inline → optimize_entry
  ↓                            └─ CFG cleanup → linked value walk
dead calls, recursion,                          → aggregates → graph
clones, escape, private storage                 → ownership → DCE → dead parameters
  └─ re-enter optimize_rs after each successful rewrite
  ↓
column jam → vectorization → late strength reduction → loop inversion
  ↓
block order → live ranges → register homes → target instruction selection
```

[Module scheduling](../../coffee/ir/src/modopt.cf) considers callees
before callers where possible. Debug slot visibility constrains private
storage elimination. [Function scheduling](../../coffee/ir/src/opt.cf)
allows three value rounds. If the final round requests more work, a
last CFG cleanup and removal of dead instructions and parameters repair
the result. A pass may make progress without requesting a new round.

Within a round, branch CSE can change a condition without changing its
successors. Both threading passes run before range analysis. Redirecting
an edge forces a new dominator computation even with the same block count.
LICM may split an edge to insert a preheader. Rebuild the graph again in
that case before strength reduction. Recompute operand uses after bulk
rewrites. Only the graph snapshot can survive a value round.

### Sharing analysis across rounds

One entry to [`optimize_entry`](../../coffee/ir/src/opt.cf) owns one
dominator snapshot. The first graph round always populates it. A later
round can read it after a no-change CFG cleanup. Removing block parameters
or dead values affects uses, while successors and predecessor order stay
fixed. Returning to the module optimizer ends the lifetime.

| Boundary | Reuse | Invalidate |
|---|---|---|
| Last inliner walk → initial value pass | [Extract and insert presence](../../coffee/ir/OPT_INLINE_ENTRY.md) on a complete walk | Any inline, or reaching either budget |
| Cleanup → graph round | Reachability, RPO, immediate dominators, predecessor rows and cycle flag | First entry or any CFG rewrite |
| CSE → range analysis | Graph only. CSE shares immutable prefixes of up to eight loads within its own walk | Any edge redirect. A write or call ends the available-load row |
| LICM → strength reduction | Reachable header edges with multiplicity | New preheader. Recompute before strength reduction |
| Live ranges → register allocation | Identity order when all starts are nondecreasing | First inversion takes the ordinary stable sort |

An attempted branch bypass must leave the IR alone when rejected. The
[threader](../../coffee/ir/src/opt_thread.cf) first checks all values used
outside the test block. It can then add parameters to a successor and
redirect the edge together. [The regression](../../coffee/ir/tests/test_opt_graph_orders.cf)
checks instruction count, argument pool, target signature and the original
use on rejection. The next experiment should share the graph with
`tc_extend` until each committed redirect. Rebuild before the next query,
even when several redirects preserve the number of blocks.

On fixed `bbc4411` sources, counting builds and reuse in an instrumented
compiler gave 9,632 builds and 1,843 reuses. A reference with fresh graphs
produced identical images at the default setting, `--strength=0` and
`--strength=7`. [The graph test](../../coffee/ir/tests/test_opt_dom.cf)
compares every predecessor row after a redirect, split and compaction.
The [joint test](../../coffee/ir/tests/joint-pipeline.md) exercises stores
through aliases and a loop backedge at both optimization levels on three
architectures. The independent inliner experiment saved 3,539 walks without
a measurable reduction in optimization time.

### When to revisit the graph

A [follow-up profile](../../coffee/ir/OPT_CFG_REENTRY.md) found that 205
of 263 re-entries shrank their function. Keep the re-entries. Carry one
cleanup flag across the value rounds of a single optimizer invocation.
Always retry jump threading, conditional folding and trap merging. If no
edge changed and the previous structural cleanup finished, skip the
reachability and block-merge walks. Invalidate on redirects and new loop
preheaders. An unchanged block count cannot prove the edges are unchanged.

[Address selection](../../coffee/ir/tests/test_addr_handoff.cf) also
affects optimizer input. A class's last method has no next sibling.
Both the indexed path and the scan now limit borrow sites by source byte
offset. A later function's local can have the same name, and an
interpolation's tokens may have been appended after the primary EOF.

## Decisions from the twenty experiments

| # | Area | Decision and proof obligation |
|---|---|---|
| 01 | Round scheduling | Stop after reverse DCE alone in an edge-free single block without allocation or aggregate candidates. A dead load from an 8 KiB allocation needs another round to remove its owner. |
| 02 | Aggregate loads | Confirm a live extract after forwarding. One scratch column records eligibility, a veto or the split base. A whole-value consumer or an edge argument vetoes splitting. Preserve the original read point. |
| 03 | Bounds checks | Require a reachable unsigned i64 comparison before allocating upper bounds. Preserve the general candidate test and backward edges in acyclic graphs. |
| 04 | Dominators | Predecessors are recorded in reverse postorder. The first reachable predecessor already has a dominator. Intersections can stop at entry. |
| 05 | CFG | Count discoveries during DFS. Preserve an unchanged prefix during compaction and update appended instructions once after merging chains. Resolve later parents in descending order. |
| 06 | Load CSE | Compare representation and type first. Resolve the searched address once on demand, within the existing alias and effect boundary. |
| 07 | Value folding | Collect pass eligibility during the linked constant-folding walk. Finish forwarding across all blocks before reassociating additions. |
| 08 | Loops | LICM remembers the outside edge. Strength reduction reuses traversal storage for individual back edges, including parallel ones. |
| 09 | Loop order | Keep jam before vectorization and inversion late. Early inversion changes the shapes recognized by the other passes. Preserve alias and zero-trip checks. |
| 10 | Branch threading | Evaluate only the parameters reached by an equality test on this incoming edge. Two edges from one predecessor can supply different arguments. |
| 11 | Inlining | Defer broad budget changes. A constant data argument can consume the entire budget before a loop call. Test the actual simplification and call frequency first. |
| 12 | Last clone | Allow a scalar field update on a fresh copy immediately before freeing a proven local original. Require compatible glue. Saved addresses, calls, other stores and user drops remain barriers. |
| 13 | Recursive effects | Keep unresolved effects conservative. Solve recursive escape facts privately and validate the complete group before publishing a summary. |
| 14 | SSA | Skip incoming edge indexing without non-entry parameters. Rescan only when a later forwarding could change an earlier unresolved parameter. |
| 15 | Registers | Stop edge-hazard detection at the first conflict. Zero means an empty interval bucket, dense IDs start at one. Keep overlapping endpoints live. |
| 16 | x86-64 | Use a 32-bit move for the exact low 32-bit mask. For 8 and 16 bits use zero extension only in place. Preserve sandbox emission and low-bit conditional selection. |
| 17 | AArch64 | Select a shifted add for multiplication by 3, 5 or 9 on i64. The shift is 1, 2 or 3 and overflow wraps. Retain multiplication by 17. |
| 18 | RV64 | Zero-extend exact low 16 or 32 bits when the mask lacks a register home. Use the selected ISA profile and keep a resident mask as a single AND. |
| 19 | Library calls | Defer cross-library folding until caller cache keys cover the bound implementation. The same signature and effects can implement either `x + 1` or `x + 2`. |
| 20 | Interactions | Exercise mutable aliases, continue, early return, zero iterations and observable destructor order together at both optimization levels. |

## What the timings show

On Linux x86-64 the baseline was the `a5a3dae` seed (`16c29b13195e`).
The candidate was the final self-hosted build (`bcaa0de032d1`). Each
compiled the **same** `a5a3dae` input on CPU 7. Discard the warm-up pair
and retain the next eight alternating pairs. Every output matched its
own compiler's first output. The final compiler was faster in all eight
pairs. The median of the paired wall-time differences was 32.3 ms.

| Median | Baseline | Final |
|---|---:|---:|
| Optimizer | 491.0 ms | 450.5 ms |
| Object build, including optimizer | 1,403.5 ms | 1,358.5 ms |
| End to end | 1,692.6 ms | 1,650.4 ms |
| Output bytes, fixed input | 1,871,544 | 1,869,912 |

The end-to-end ranges were 1,667.4–1,719.1 and 1,621.3–1,689.9 ms.
The final compiler built from its **own updated source** occupies
1,872,888 bytes. For the incremental workload with a different input,
see the [paired edit report](performance-paths.md).

The first x86-64 candidate also used byte and halfword zero extension
between different registers. On a Ryzen 9 8945HX, six alternating pairs
after warm-up changed the median of [bits](../../coffee/ir/bench/bits.cf)
from 856.4 to 886.0 ms and [hash](../../coffee/ir/bench/hash.cf) from
403.9 to 414.3 ms. These runs establish a regression on this workload.
They do not isolate instruction latency from code alignment. Restricting
the transform restored byte identity with the baseline for all eleven
Linux x86-64 benchmark executables. Their expected outputs and exit codes
passed. The backend changes make no general claim about program speed.

## Reproduce on Linux x86-64

Use a clean checkout for the new build and an empty directory under
`target`. The example pins to CPU 7. Choose an available logical CPU.
The previous compiler is the committed seed at `a5a3dae`.

```bash
set -euo pipefail
root=$PWD
d="$root/target/optimizer-check"
mkdir -p "$d/input"
export TMPDIR="$d" TMP="$d" TEMP="$d"
git archive a5a3dae coffee library | tar xf - -C "$d/input"
git show a5a3dae:coffee/driver/seed/coffee2-x86_64.gz | gzip -dc > "$d/base"
chmod +x "$d/base"
coffee/driver/tools/build-from-seed.sh "$d/current"
cd "$d/input"
inc=()
for p in driver ir ld own types sema parser lexer; do inc+=(-I "coffee/$p/src"); done
for r in {0..8}; do
    order=(base current/coffee2)
    if ((r % 2)); then order=(current/coffee2 base); fi
    for v in "${order[@]}"; do
        name=${v%%/*}
        s=${EPOCHREALTIME/./}
        taskset -c 7 "$d/$v" coffee/driver/src/main.cf "${inc[@]}" \
            -j 1 --static --verify --time -o "$d/out" > "$d/$r-$name.time" 2>&1
        e=${EPOCHREALTIME/./}
        echo "$r $name $((e-s)) us"
        if ((r == 0)); then cp "$d/out" "$d/ref-$name"; fi
        cmp "$d/out" "$d/ref-$name"
    done
done
```

For future changes measure baseline, A alone, B alone and A followed by B.
Add the reverse order only where both preconditions hold. Verify that
each transformation fired, compare observable results at both levels and
retain a negative case. The current integration measured cumulative
groups and a final paired build. It does not attribute a speedup to every
individual pass. Next, count why functions re-enter optimization after
module rewrites, and track changes to edges, arguments, addresses and
uses separately before replacing any of the remaining rounds.
