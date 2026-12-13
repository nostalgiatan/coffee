# coffee/parser

The parser of the second-generation (self-hosted) Coffee compiler, written in Coffee.
It takes the token table of `coffee/lexer` and builds a syntax tree.

## API

```coffee
from parser import *

let a = parse("def add(a: int, b: int) -> int:\n    return a + b\n")
a.root                       # node id of the Program
a.kind[n]                    # int(Nk.X)
a.child[n], a.next[n]        # first child, next sibling (-1 = none)
a.pa[n] .. a.pd[n]           # kind-specific payload: node ids, token ids or flags
a.tok[n], a.end[n]           # token range [tok, end) the node covers
a.err_count                  # number of errors; a.err_code[i], a.err_tok[i] describe them
```

The tree is a table of `buf<int>` columns, not a pointer graph, so building it allocates
only when a column grows. `src/ast.cf` lists the node kinds (`enum Nk`), what each payload
column means for each kind, and the error codes (`enum Ec`). Types are not parsed into
trees: a `TypeRef` node covers the tokens of the type.

## What it does

- Explicit mutable borrows use `&mut value` in expressions and `&mut T` in types.
  Parameter and receiver declarations keep `mut x: T` and `mut self`.
- Recursive descent with precedence climbing; `not a == b and c` groups as `(not (a == b)) and c`.
- `->` introduces the result of a `def` or a `match` arm. `@catch(handler)` goes on its own line before a function.
- The parser recognizes `raises Error` after an explicit result type, `try:` paired with
  `except Error as err:`, and `?` immediately after a call's closing parenthesis.
  The three contextual keywords remain available as ordinary names elsewhere.
- Never aborts: a malformed construct records an error (kind, token) and the parser
  resynchronises at the next statement. A nesting deeper than 200 records one `TooDeep`
  error and ends the parse instead of overflowing the stack.
- `c` is an ordinary name except in `c def` and after `of`.
- `>>` closes two type argument lists (`List<List<int>>`).

The parser handles expressions inside f-strings. Semantic checks run in the next stage.

## Layout

| file | role |
| --- | --- |
| `src/ast.cf` | `enum Nk`, `enum Ec`, payload documentation |
| `src/parser.cf` | class `Ast`, `parse` |
| `src/tree_shape.cf` | compact text form of a tree (`shape`, `miss_parse`, `miss_error`) |
| `src/tree_dump.cf` | printers for debugging |
| `tests/test_*.cf` | one program per area; each exits with its number of failed checks |
| [Corpus checker](../driver/tools/corpus.md) | `--stage parser` parses each entry and its imports |

The shape form prints one letter per node (see `node_char`) and its operands in
parentheses: `1 + 2 * 3` is `P(;([+](i[*](ii))))`.
It uses `H` for `Raises`, `J` for `Try`, and `k?` for calls marked for propagation.
See the [phase 4 report](PHASE4.md) for AST fields and targeted test results.
The [phase 5 report](PHASE5.md) covers parameter modes, named construction,
explicit call types, scoped bindings and the plain assignment flag.

## Running

```bash
cd coffee/parser
tea test -j 1
```

The lexer is a package dependency in `coffee.toml`. See the [corpus examples](../driver/tools/corpus.md)
for a parse-only pass over the lexer and parser sources.
