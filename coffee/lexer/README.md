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

`Tokens` uses `buf<u8>` for the kind and four `buf<u32>` columns for positions,
17 bytes per slot. For index `i`, `kind[i]` is an integer
such as `int(Tk.Ident)`, `start[i]` and `end[i]` delimit a half-open byte range in
the original source, and `line[i]` and `col[i]` start at one. `count` includes
the final `Eof`. See [token kinds](src/token.cf).
Use `int(...)` for cursors that need signed arithmetic or a wider range.
The input length must be less than 4,294,967,295 bytes so the one-based
EOF line and column fit. Larger lengths produce `Error` and `Eof` before
scanning. [Column tests](tests/test_compact_tokens.cf) cover growth and unsigned positions.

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
| `src/lexer.cf` | `Tokens`, `lex` |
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
