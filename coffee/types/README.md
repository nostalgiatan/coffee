# coffee/types

Coffee's type checker is written in Coffee. It uses the parse tree from
`coffee/parser` and the names resolved by `coffee/sema` to assign a type
to each expression and report mismatches. [RULES.md](RULES.md) defines the
project's rules. The Rust compiler's `src/types/` is a reference for the
cases to cover.

    let g = new_globals()
    let t = new_tys()
    let a = parse(src)
    let m = declare_module(&mut g, &a, "main")
    check(&mut a, &mut g, m)
    declare_types(&mut t, &mut g, &a, m)
    let r = check_types(&mut t, &mut g, &mut a, m)
    r.diags.n                              # findings; r.node[n] is the type of node n

For each imported module, run both `declare_module` and `declare_types`
before declaring the importing module.

## Layout

- `src/ty.cf` interns types so equal types have the same ID.
- `src/type_ref.cf` prints types with `show` and defines the byte-text `Out` used by tests.
- `src/reader.cf` defines `Reader`, which maps type spellings (`&mut [u8]`, `(int, str)`,
  `Box<int>`) to IDs and reads function signatures in a module's scope.
- `src/declare.cf` records declared types in the `ty` column of the symbol table.
- `src/storage.cf` gives all stages a common table of type representations, sizes,
  ownership, drop and clone rules. See [STORAGE.md](STORAGE.md).
- `src/typer.cf` defines `Typer` for expressions, statements, calls and generics.
- `src/types_diag.cf` uses the Rust compiler's E100…E112 diagnostic numbers.
- `src/types_probe.cf` contains test helpers.

## Top-level function lookup

`new_typer` indexes ordinary and generic functions before checking global
initializers. With the same AST and globals, `ty.fn_decl(g, a, tok)` returns
the first top-level function node in the current module with that spelling,
or `-1` for an invalid token or a missing function. This uses the module's
symbol table and ignores local bindings and imports. To check declaration
identity, also require `f >= 0 and a.pa[f] == tok`.

The index costs one integer per global symbol row. Modules without generic
functions skip the lookup during type argument checks. Otherwise the checker
counts type parameters on the indexed declaration, including parameters
that do not occur in the signature.

## Testing

    tea test -j 1

The [corpus checker](../driver/tools/corpus.md) with `--stage types` checks each entry
and its imports and reports how many visited nodes received a type.
Use [`corpus --probe --stage types`](../driver/tools/corpus.md#probing-findings)
for the token, line, expected and actual types of each finding.

The [ported tests](../compat/README.md) cover historical Rust programs.
The driver registers C function signatures from `.cfc` files before type checking.

## Historical comparison

A comparison with the Rust compiler covered 896 programs. Both accepted
673 and rejected 56, with 0 false positives. The 74 programs rejected by
Rust but accepted by this checker mostly involve ownership and borrow
errors (the next stage), undefined names and
declarations (`coffee/sema` reports those), and C functions called with the wrong types.
