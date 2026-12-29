# coffee/lexer

The self-hosted lexer converts source text into a token table for the
[parser](../parser/README.md).

## API

```coffee
from lexer import *

def main() -> int:
    let src = "def add(a: int) -> int:\n    return a\n"
    let t = lex(&src)
    return t.kind[t.count - 1] - int(Tk.Eof)
```

`Tokens` stores token kinds in a `buf<u8>` and positions in four `buf<u32>`
columns. Each slot takes 17 bytes. At index `i`, `kind[i]` holds an
integer such as `int(Tk.Ident)`. The offsets `start[i]` and `end[i]` delimit
a half-open byte range in the original source. Both `line[i]` and `col[i]`
start at one. `count` includes
the final `Eof`. See [token kinds](src/token.cf).
Use `int(...)` for cursors that need signed arithmetic or a wider range.
The input length must be less than 4,294,967,295 bytes so the one-based
EOF line and column fit. Larger lengths produce `Error` and `Eof` before
scanning. [Column tests](tests/test_compact_tokens.cf) cover growth and unsigned positions.

Use `lex_bytes(&bytes, size)` for a fresh scan of an existing `buf<int>`.
Pass the same logical byte length to comment and f-string scanners.
Each scan uses its own bound, so callers can interleave sources without
saving lexer state. Bytes in spare buffer capacity are ignored.
To supply a capacity hint, create `new_tokens_with_capacity(slots)` and pass
it to `lex_into`. Count slots in tokens, including layout and `Eof`. The
caller chooses the estimate. The table starts empty, accepts a zero hint and
grows all five columns together if needed. `new_tokens()` starts at 64 slots.
Appending a slice preserves earlier tokens and adds its own `Eof`.

## What it does

- Python-style layout: `Newline`, `Indent`, `Dedent` tokens; blank and comment-only lines are
  ignored; a newline inside `()[]{}` or after a trailing binary operator / `=` continues the
  statement, except after the `int(N)+` / `int(N)-` size suffix and after a `>` that closes
  type arguments (`buf<int>`).
- Comments: `#` starts a line comment even in `#word`. `/* ... */` spans lines. `//` divides integers.
- Literals: decimal, `0x`/`0b`/`0o`, `_` separators, floats with exponent, strings with
  `\n \t \r \\ \" \' \0 \xHH`, `f"..."`, char literals.
- `True` and `False` are boolean literals. `and`, `or` and `not` are whole words. `!=` compares for inequality.
- `take` and `mut` are keywords. `&mut` produces `Tk.Amp` followed by `Tk.KwMut`.
  `copy`, `clean`, `from`, `import`, `raises`, `try` and `except` are identifiers.
  `?` produces `Tk.Question` and does not continue a line.
- Static calls such as `T.make()` use the same dot token as instance calls. Two adjacent colons produce two `Tk.Colon` tokens.
- Malformed input never aborts: it becomes an `Error` token (unterminated string/comment, bad
  escape, bad number or char, stray byte, unbalanced bracket, tab indentation, inconsistent dedent).

An f-string is one token. The parser lexes its embedded expressions separately.

## Layout

| file | role |
| --- | --- |
| `src/token.cf` | `enum Tk` |
| `src/lexer.cf` | `Tokens`, `lex`, `lex_bytes`, `lex_into` |
| `src/check.cf` | assertion helpers for tests (`miss_shape`, `miss_text`, ...) |
| `src/dump.cf` | token printers for debugging |
| `src/say.cf` | shared output helpers using `from libc import write of c` |
| `src/main.cf` | demo entry point |
| `tests/test_*.cf` | one program per area; each exits with its number of failed checks |

## Running

After [bootstrap](../driver/README.md#bootstrap-on-linux), start at the repository root.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/lexer && tea test --compiler "$W/coffee2" -j 1)
(cd coffee/lexer && tea run --debug --whole)
```

## Verification

- `tests/test_*.cf` pin the behaviour per area, including error recovery and the `;`, UTF-8 and
  `#`-inside-a-string cases found while verifying.
- The `invariants` check in `check.cf` runs on a realistic program with ranges ordered and inside the source,
  positions monotonic, Indent/Dedent balanced, and the text between tokens only blanks or comments.
- [The Coffee differential fuzzer](tools/README.md) compares random inputs with an
  independent lexer in `tools/ref_lexer.cf` and checks structural invariants. It distinguishes
  `Tk.Question` from other operators and checks its spelling. Run `fuzz <seed> <count>`
  or replay a single input with `fuzz <seed> --case <index>`.
- A non-ASCII character outside a string or comment is one `Error` token, not one per byte.

## Measuring fresh scans

[bench_lex.cf](tools/bench_lex.cf) takes a pass count, a starting slot count
per file and one or more input paths. Run from the repository root on Linux
with the bootstrapped `coffee2` on PATH.

```bash
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
coffee2 coffee/lexer/tools/bench_lex.cf -I coffee/lexer/src -I library/std/src \
    -j 1 -O1 --static -o work/bench_lex
work/bench_lex 400 0 library/std/src/*.cf
work/bench_lex 8 0 coffee/parser/src/parser.cf
work/bench_lex 0 0 library/std/src/*.cf > work/std.columns
```

The tool loads each source and warms up once before timing. Every measured
scan allocates a fresh table. A slot count of zero uses normal growth. To
isolate scanning, use the same sufficiently large slot count for both builds.
`cpu_ns/pass` covers one pass over all inputs in process CPU time. `columns`
sums the final capacities in bytes across files. Peak RSS includes the input
buffers, allocator and other process memory and must be measured separately.

With zero passes the tool writes binary records to stdout. Each record
contains the native 64-bit count followed by the live kind, start, end, line
and column arrays. Compare outputs from the same host and inputs with `cmp`.
[Range tests](tests/test_lex_ranges.cf) also pin recovery, indentation and
source positions for appended slices.

### Identifier scanning

The lexer folds ASCII case and tests each letter or digit range with an
unsigned subtraction and comparison. Bytes below the lower bound wrap above
the range. The underscore is checked separately. [Byte class tests](tests/test_tokens.cf)
compare all 256 inputs with explicit ASCII ranges, including the expression
starters in f-strings. With the `bccca0d` compiler at `-O1`, `skip_ident`
loads the logical source length once and inlines `is_ident` in its checked loop.

On Linux x86-64, five alternating runs of each build against the same
128 files (`coffee/{driver,parser,sema,types,own,ir,lexer}/src/*.cf`, 451,848
tokens) with `bench_lex 18 0` gave median CPU times of 22.03 ms per pass
at `bccca0d` and 20.84 ms after this change. With `bench_lex 360 16384` on
`coffee/parser/src/parser.cf`, the medians were 633 and 565 µs. These
measure fresh lexer scans only. Both builds produced identical token columns.
