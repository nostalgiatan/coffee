# Extract work after module inlining

The initial entry in [the CFG study](OPT_CFG_REENTRY.md) always ran both
extract passes. The inliner already walks all linked instructions when
looking for another eligible call. On a complete walk, reuse that information
immediately in the first optimizer entry.

- Without Extract, skip both entry walks.
- Without Insert, skip folding but keep hoisting and duplicate elimination.
- After any inline, discard both observations. The copied body can add
  either operation. At 16 inlines or 3,000 instruction slots there may be
  no complete walk of the current body. Keep both passes in that case.

No fact crosses the next rewrite. All value rounds, CFG cleanup and later
module entries keep their previous scheduling. The former boolean result
of inline_calls was unused by its sole caller.

## Local measurement

Both compilers built the same bbc4411 driver input on Linux x86-64 with
one job, static linking and verification. An instrumented candidate counted
linked instructions at initial entry, before folding or hoisting.

| Initial work | Functions | Linked instructions | Entry walks avoided |
|---|---:|---:|---:|
| Neither pass | 1,224 | 40,642 | 2,448 |
| Hoist only | 1,091 | 133,077 | 1,091 |
| Both, including conservative fallback | 388 | 185,070 | 0 |

This skips 3,539 of 5,406 initial walks and 214,361 instruction visits.
Both skipped passes would have been no-ops. The figures exclude opcode
checks during inlining. Three ABBA groups measured the optimize stage at
441 ms median before (435–442) and 441.5 ms after (431–447). There was
no measurable whole-stage gain.

Baseline and candidate executables for the original input matched byte
for byte at default settings and separately with `--strength=7`. Three
candidate compiler generations also matched. The [entry cases](tests/test_opt_inline_entry.cf)
exercise aggregate operations introduced by the callee and both limits.
