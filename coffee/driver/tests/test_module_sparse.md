# Sparse module edits

Use a local Coffee compiler to run [test_module_sparse.cf](test_module_sparse.cf)
from the repository root. Create the scratch directory on the project disk.

```bash
set -eu
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
coffee2 coffee/driver/tests/test_module_sparse.cf -j 1 \
  -I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -o work/test_module_sparse
work/test_module_sparse
```

The test compares every token column with a fresh lex across short and
long gaps, CRLF, comments, continuations, a tab error and a closing dedent.
Late invalid edits must force a fresh lex. It also varies source bytes and
token layout independently. The compiler digest scopes the suite receipts.
The new grouping changes their digest while preserving the original checks
for source identity, syntax eligibility and ownership approval.

## Disk and diagnostic checks

Use an unprivileged account and a private scratch directory. Give two
ordered include directories a `leaf.cf` with the same size and timestamp.
Import its function as `v`, then use `let v = v()` in the entry function.
Make the earlier file unreadable and verify that the later file wins.
Restore read access and change only the earlier return digit while keeping
its timestamp fixed. Check the new exit status and one parsed module.
An unmatched opening parenthesis must produce a parse error. With both
files unreadable the driver must report a missing module.

## Local timing on Linux x86-64

Build both drivers with the same seed at default optimization. Give each
driver a separate cache and output path. Use the same copy of the
`2c5113f` compiler sources for both inputs and run with `--static --time
-j 1 --incremental DIR`. After populating the caches, alternate the exit
code of `usage()` between 3 and 2 with a fixed file timestamp. Reverse the
order of the two drivers after each edit and restore pair.

The table gives medians in milliseconds from ten pairs on CPU 7. The phase
sum is computed per invocation. Wall time covers the compiler subprocess.

| Measurement | Baseline | Candidate |
|---|---:|---:|
| Flatten and rename, 20 builds | 68 | 62 |
| Wall time, edits only | 163.5 | 158.2 |
| Wall time, edits and restores | 163.66 | 158.01 |

Each measured build compiled one unit, reused 143 and skipped 1,494 bodies.
The two executables matched byte for byte at every step and returned the
expected status. The original graph fits below the old token capacity.
A separate capacity experiment added 75 small functions to a scratch copy
to cross 524,288 tokens. With only the capacity limit varied, median flatten
time fell from 53 to 47 ms over eight builds. The larger initial limit can
reserve up to one additional MiB per 32-bit column on large inputs.
