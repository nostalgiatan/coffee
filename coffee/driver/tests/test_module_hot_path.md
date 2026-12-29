# Single-file edit checks

## Native receipts and import replay

Run `python3 -B coffee/driver/tests/test_module_receipts.py path/to/coffee2`
with a native compiler supporting `--modules`. The test edits an imported
unit, checks the linked result, and truncates or extends the object, CFLIB
and three sidecars individually. Each damaged file must force a miss and
be repaired before the next manifest hit.

Import replay reserves two path offsets per source. It still checks earlier
search misses. When a module is reused, its verified key and runtime marker
stay alive until the link manifest is written. PE and Mach-O record the
digest of each buffer passed to the linker. A later invocation reads the
files again, including the sidecars and the output image.

## Existing Linux fixtures

Run the tests from the source root with a private scratch directory on disk.
Put a compiler on PATH and the candidate driver at `work/candidate`.
The CLI fixtures invoke `coffee2` by name. Fixtures that call `chdir`
need the normal host linker.

```bash
set -eu
mkdir -p work/bin
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
cp work/candidate work/bin/coffee2
inc=()
for pkg in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$pkg/src")
done
root=$PWD
for test in module_sparse module_tokens module_tail module_packed \
            binding_reuse incremental_suites incremental_semantics incremental_keys; do
    dir=$(mktemp -d "$TMPDIR/$test.XXXXXX")
    coffee2 "coffee/driver/tests/test_$test.cf" "${inc[@]}" -j 1 -o "$dir/run"
    (cd "$dir" && PATH="$root/work/bin:$PATH" ./run)
done
```

[Token replay](test_module_tokens.cf) checks the 1,023 and 1,024 byte
boundary, relocation, an equal-width operator change and an indentation
error after a hit. It compares all five token columns with a fresh lex.
The 16 KiB whole-program gate and the upper bounds on cached spans remain
in force. [Suite hashing](test_module_sparse.cf) compares both lanes with a
four-byte reference for every starting offset from 0 through 7 and length
from 0 through 16. The x86-64 path reads two groups together. Other
targets retain the byte assembly loop.

All eight tests passed on Linux x86-64. A separate CLI comparison used
an entry larger than 16 KiB and an imported file between 1 and 4 KiB.
With warm caches, a tab, an open parenthesis, an undefined name and a
missing imported declaration each returned 1 with byte-identical
diagnostics across both drivers. Fixing the source produced identical
executables. The sparse test also compiled to a verified AArch64 Linux
object. It was not executed on AArch64.

## CPU 7 comparison

Build both drivers with the same seed, default optimization, the include
order above and `--static -j 1`. Use a single untouched copy of the
`90e7990` compiler sources as their shared input. Give each driver its
own cache and output. Pin each invocation with `taskset -c 7` and pass
`--static -j 1 --time --incremental DIR`. Populate each cache and verify
a manifest hit before timing. Change only the last return in `usage()`
from 2 to 3 and back, preserving the entry timestamp. Alternate driver
order after each edit and restore pair. Measure from invocation through
exit with Bash EPOCHREALTIME, then compare the outputs and run them
without arguments outside the timed region.

Eight pairs on a Ryzen 9 8945HX gave these medians in milliseconds.
The phase sum is calculated per invocation. All samples are included.

| Measurement | Baseline | Candidate |
|---|---:|---:|
| Edit, wall time (range) | 169.15 (167.73–242.31) | 162.31 (159.21–226.76) |
| Edit, flatten | 49 | 43 |
| Edit, rename | 16 | 15 |
| Edit, flatten + rename | 65.5 | 58 |
| Restore, wall time (range) | 172.86 (167.70–206.72) | 160.75 (158.41–163.89) |
| Edit and restore, wall time | 169.85 | 160.87 |

Each measured build compiled one unit, reused 145 and skipped 1,523
bodies. Every executable matched the corresponding baseline byte for
byte and returned 3 after the edit or 2 after restoration. The restored
suite records matched after excluding the build context and final seal.

Token records grew from 108 files (4,089,536 bytes) to 137 (4,246,528
bytes). The Linux x86-64 driver also requests transparent huge pages for
complete aligned 2 MiB regions inside the preallocated flat text. The
kernel may decline the hint. This host used the madvise policy. Timing
ranges overlap and the gains can vary with memory policy and load.
