# Differential lexer checks

After [bootstrap](../../driver/README.md#bootstrap-on-linux), run these commands
from the repository root on Linux. The standard library reads arguments
from `/proc/self/cmdline`. The final command
uses the seed and case count from [CI](../../../.github/workflows/ci.yml).

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W"
"$W/coffee2" coffee/lexer/tools/fuzz.cf -I coffee/lexer/src -I library/std/src \
    -j 1 --static -o "$W/fuzz"
"$W/fuzz"
"$W/fuzz" 42 --case 1
"$W/fuzz" 20261212 10000
```

`fuzz.cf` runs two fixed checks for `?` before the random cases. The default seed is 1
and the default count is 300. Each zero-based index and signed decimal seed initialize
a separate Park-Miller stream. Each input joins 1 to 25 fragments without adding spaces.
Adjacent fragments can merge into identifiers, literals, operators or comments.
The generator and case numbering are specific to this Coffee tool.

On the first random mismatch the tool prints the escaped input, expected and actual
shapes, violation count and replay arguments. Run `"$W/fuzz" <seed> --case <index>`
with the same generator to print and check that input alone after the fixed checks.
Exit codes are 0 for agreement, 1 for a failed check and 2 for invalid arguments.

## Coverage and limits

`ref_lexer.cf` scans the input directly using its own vocabulary, literal handling,
bracket depth, indentation stack and newline rules. Only the driver calls the compiler
lexer, `shape_char` and `invariants`. The driver gives `Tk.Question` the distinct
shape `?` and verifies that its source slice is exactly one question mark.
It checks token classes and structural invariants, including on malformed input.
Most operators still share `o` and keywords share `k`. Matching shapes alone cannot confirm
the exact kind, span or position of every token. Generated inputs include UTF-8
and malformed Coffee, but do not cover arbitrary binary data.

## Historical validation

- Seeds 1, 42 and -77 passed 300, 10,000 and 30,000 random cases respectively.
- A temporary driver copy mapped `Tk.Question` to `o` in the random comparison.
  The batch `42 100` failed at index 1. Replay `42 --case 1` reproduced the same
  source and shape difference with exit 1. The unmodified driver passed that replay.
- Zero count, negative replay index and nonnumeric seed each exited 2.
- After the standard library adopted checked file and argument errors, the final
  bootstrapped compiler built the static runner. Seed 20261212 passed 10,000 cases.
