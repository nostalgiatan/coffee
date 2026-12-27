# Module optimizer re-entry after escape analysis

On Linux x86-64, we built the a4315cd compiler source locally with
`-j 1 --static --verify`. Immediately before and after each module call to
`optimize_rs`, we counted linked instructions and blocks. The initial call includes
functions without inlining. Repeated layers count separately. A smaller
function is one with fewer linked instructions on exit. Net reductions
exclude the triggering rewrite itself. Equal sizes can hide operand changes.

| Trigger | Calls | Smaller | Net instructions removed | Net blocks removed |
|---|---:|---:|---:|---:|
| Initial | 2662 | 2498 | 91815 | 48178 |
| Dead calls | 1 | 0 | 0 | 0 |
| Tail recursion | 6 | 1 | 4 | 0 |
| Clones | 0 | 0 | 0 | 0 |
| Escape | 142 | 113 | 1085 | 645 |
| Self inline | 3 | 3 | 14 | 12 |
| Private storage | 31 | 21 | 41 | 0 |
| Jam, vectorization or late strength | 28 | 14 | 170 | 31 |
| Inversion | 50 | 50 | 185 | 17 |

Keep the value rounds after escape. The final drop walk already visits all
linked instructions after glue inlining. Record whether Extract and Insert
occur there. Only Free removal and Alloc conversion follow before re-entry.
Resample if future rewrites can introduce either opcode. No graph, address,
operand or use information survives through this shortcut.

On the same input, 136 entries had no Extract (33,819 linked instructions),
two had Extract without Insert (677), and four retained both passes (1,978).
The first group skips folding and hoisting. The second skips folding only,
since repeated extracts can still be shared. This avoids 274 complete walks
and 68,315 instruction visits in those walks. The extra opcode checks run
even when escape analysis finds no opportunity. We did not measure wall time.

The baseline and candidate compilers produced byte-identical executables
from the baseline input. Candidate generations two and three also matched.
See `tests/test_opt_ownership.cf` for the size rejection, dead load,
duplicate extracts and insert-fed extracts.
