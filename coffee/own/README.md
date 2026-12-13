# coffee/own

The ownership and borrow checker of Coffee, written in Coffee. It reads the typed tree of
`coffee/types` (the types of declarations and the storage table decide what is a resource) and
reports moves of things that are still needed, uses after a move or `del`, borrows that clash,
and references to locals that escape. The rules are in [RULES.md](RULES.md).

    let r = check_types(&mut t, &mut g, &mut a, m)
    let f = check_own(&t, &mut g, &a, &r)
    f.diags.n          # findings; oe_number(f.diags.code[i]) is the Rust compiler's number
    f.moved_at[n]      # 1 where name node n is an implicit move (the last use)
    f.exit_of[d]       # for declaration node d: 1 owned at scope end, 2 gone, 3 on some paths

## How it works

Each function becomes a graph of events (`Flow`). Liveness runs backwards, move state and
loans run forwards to a fixed point, and one last pass reports. Because "is it used again?" is
answered on the graph, `return`, `break`, `continue` and loops need no special cases, and
`s` is moved exactly when no later path uses it.

## Layout

- `src/own_diag.cf` — findings (E300 E301 E302 E303 E400 E401).
- `src/own.cf` — `Flow`: the builder, liveness, move state, loans, the driver `check_own`.
- `src/own_probe.cf` — helpers for tests.
- `tests/` — Coffee tests. The [corpus checker](../driver/tools/corpus.md) runs through
  ownership checking by default (`--stage own`).
  Use [`corpus --probe --stage own`](../driver/tools/corpus.md#probing-findings)
  to print each finding with its entry index, code, line and token.
  The [ported tests](../compat/README.md) exercise the former Rust cases in Coffee.

Run `tea test -j 1` from `coffee/own`.
