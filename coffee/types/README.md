# coffee/types

The type checker of Coffee, written in Coffee. It reads the parse tree of `coffee/parser`
and the names resolved by `coffee/sema`, gives every expression a type and reports what does
not fit. The rules are in [RULES.md](RULES.md); they are this project's own, with the Rust
compiler's `src/types/` as a reference for what has to be handled, not as the specification.

    let g = new_globals()
    let t = new_tys()
    let a = parse(src)
    let m = declare_module(&mut g, &a, "main")
    check(&mut a, &mut g, m)
    declare_types(&mut t, &mut g, &a, m)
    let r = check_types(&mut t, &mut g, &mut a, m)
    r.diags.n                              # findings; r.node[n] is the type of node n

Modules a module imports from are declared (both `declare_module` and `declare_types`) first.

## Layout

- `src/ty.cf` — the type table: interned types, equal types have equal ids.
- `src/type_ref.cf` — printing types (`show`) and the byte-text `Out` used by tests.
- `src/reader.cf` — `Reader`: spelled types (`&mut [u8]`, `(int, str)`, `Box<int>`) to ids,
  and the signature of a function in a module's scope.
- `src/declare.cf` — the declaration pass; types go in `ty` of the symbol rows.
- `src/storage.cf` — the storage of every type (representation, size, ownership, drop, clone),
  one table described in [STORAGE.md](STORAGE.md); no stage decides these for itself.
- `src/typer.cf` — `Typer`: expressions, statements, calls, generics.
- `src/types_diag.cf` — findings (the Rust compiler's E100…E112 numbers).
- `src/types_probe.cf` — helpers for tests.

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

Differential against the Rust compiler on 896 programs:
673 both accept, 56 both reject, 0 false positives. The 74 programs it rejects and this
does not are mostly ownership and borrow errors (the next stage), undefined names and
declarations (`coffee/sema` reports those), and C functions called with the wrong types.
