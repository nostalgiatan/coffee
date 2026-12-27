# CFG cleanup across value rounds

In a follow-up to [the escape study](OPT_REENTRY.md), we compiled ce4d4c3
on Linux x86-64 with one job, default optimization and `--static --verify`.
Of 263 calls after the initial pass, 205 shrank the function. The net savings
of 1,524 linked instructions and 721 blocks justify keeping module re-entries.

## What changed on re-entry

The probes bracketed each call in `optimize_selected` after the triggering
rewrite. Each layer counts separately. The last three columns count calls
reporting a change over calls made. Fold and hoist refer to the entry
extract passes. Cleanup includes the final call at the value-round limit.

| Trigger | Entries | Smaller | Net instructions removed | Fold | Hoist | CFG cleanup |
|---|---:|---:|---:|---:|---:|---:|
| Initial | 2,671 | 2,505 | 92,305 | 93/2,671 | 97/2,671 | 3,047/5,126 |
| Dead calls | 1 | 0 | 0 | 0/1 | 0/1 | 0/1 |
| Tail recursion | 6 | 1 | 4 | 0/6 | 0/6 | 0/12 |
| Escape | 143 | 115 | 1,109 | 0/4 | 2/6 | 122/268 |
| Self inline | 3 | 3 | 14 | 0/3 | 0/3 | 3/4 |
| Private storage | 31 | 21 | 41 | 0/31 | 0/31 | 6/54 |
| Jam, vectorization or late strength | 28 | 14 | 170 | 0/28 | 0/28 | 9/52 |
| Inversion | 51 | 51 | 186 | 0/51 | 0/51 | 58/158 |

No clone re-entry occurred. Folding inside value rounds changed 71 of
359 calls and removed 809 extracts, all during initial entries. Hoisting
after escape changed two functions while removing only one instruction.
With `--strength=7`, the late loop group re-entered 2,671 times and hoisting
changed two of those calls. Instruction counts miss moves, so a zero
in this sample alone does not justify disabling a pass. The third value round still
reported changes 204 times, with 27 productive final CFG cleanups.

## One bit per optimizer entry

[opt.cf](src/opt.cf) starts each entry with an outstanding reachability and
merge check. Dropping unreachable blocks makes every remaining block
reachable. If merging then finds no eligible jump, both facts hold until
the graph changes. A merge leaves holes, so it keeps the check pending,
including at the eight-iteration limit.

Always try jump threading, branch folding and trap sharing. DCE can expose
a jump and forwarding can decide a condition. If any of the three rewrites
fires, run both checks. Otherwise skip them when the preceding scan settled
the graph. Between rounds, both edge-threading passes and LICM preheader
insertion invalidate the result where dominators are rebuilt. Edge redirection
alone can strand a block with unchanged block and edge counts. Other value
passes preserve successors and plain jump terminators. Future graph rewrites
must also invalidate the result. No graph data survives a round.

## Scan counts and timing

Count calls at the entry to each analysis. Each pair consists of one
`drop_unreachable` and one `merge_blocks`. Edge slots sum `f.ne` at merge
entry, including holes examined by its predecessor loop.

| Input mode | Pairs before | Pairs after | Skipped within cleanup | Skipped across rounds | Edge slots before | Edge slots after |
|---|---:|---:|---:|---:|---:|---:|
| Default | 11,150 | 6,171 | 3,245 | 1,734 | 940,396 | 586,729 |
| Strength 7 | 15,905 | 10,173 | 4,179 | 1,553 | 1,429,210 | 965,284 |

The default run avoided 44.7% of both scans. All 5,114 productive drops
and 2,372 productive merges remained. Strength 7 exercised 1,147 rounds
with threading redirects and 1,270 preheader rebuilds. After excluding
scan probes, both pairs of traces matched byte for byte, including pass
change flags, round counts and function size deltas.

A native Coffee microbenchmark built a 256-block chain of conditional
branches to the next block or the common exit, with one entry flag. Each
of 20,000 iterations appended an unreachable return and required cleanup
to restore 256 blocks. It checked the verifier and flag use count at exit.
Four runs per version in ABBA order twice gave median times of 624 ms
before and 479.5 ms after. This isolates a productive drop followed by
a redundant scan. The full compiler's `--time` optimize stage in three
ABBA groups measured 438 ms before (437 to 447) and 444 ms after (432 to 461)
at the median. The measurements show no whole-stage speedup.

## Output and tests

Build each compiler with the same seed, include directories, `-j 1 --verify`.
Use both to compile the unchanged ce4d4c3 driver and dependencies with
`-j 1 --static --verify`, then repeat with `--strength=7`. Keep a separate
copy of the original IR source directory on the input include path.
Uninstrumented outputs matched by `cmp` in each mode.

| Input | Bytes | SHA-256 |
|---|---:|---|
| Default | 1,881,080 | `2af93e1e0f1ac20f77d49155bf5ad3a91cfbd3f469e608bd9571c337bb9c8385` |
| Strength 7 | 1,885,272 | `488399fe946d42bd3aa01ca99b9f9f741b572188a454f4e74a46cdb12971a5c1` |

Three generations built from the changed source also matched.
[test_opt_schedule.cf](tests/test_opt_schedule.cf) passed on both versions.
Separate mutations that forgot merge holes, ignored a newly exposed jump
or missed a redirect failed cases 1, 2 and 3 respectively. All 11 optimizer
test programs plus `test_module` and `test_private_objects` passed locally.
Four required disabling the LeakSanitizer exit check under ptrace. Leak
detection, other targets and the full suite remain unverified.
