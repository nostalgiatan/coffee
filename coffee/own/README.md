# coffee/own

Coffee's ownership and borrow checker is written in Coffee. It reads the typed
syntax tree from `coffee/types` and uses declaration types and the storage table
to identify resources. It reports moves of values still needed later, uses after
a move or `del`, conflicting borrows and escaping references to locals.
See [RULES.md](RULES.md) for the rules.

    let r = check_types(&mut t, &mut g, &mut a, m)
    let f = check_own(&t, &mut g, &a, &r)
    f.diags.n          # findings; oe_number(f.diags.code[i]) is the Rust compiler's number
    f.moved_at[n]      # 1 where name node n is an implicit move (the last use)
    f.exit_of[d]       # for declaration node d: 1 owned at scope end, 2 gone, 3 on some paths

## Reusing checked functions

After a successful check, export `own_result(&f, n)` and `own_carrier(&f, n)` for
each typed `Nk.Fn` node, including methods. The first value is a mask of the
inputs that may reach the result. Bit 0 denotes the first parameter, including
`self` for an instance method. Positions 60 and above are always considered
possible. Preserve both `0` (empty set) and `-1` (unknown or inapplicable).
An invalid index, a non-function or an untyped node yields `-2` and cannot be
reused. The boolean records whether the return type can carry loans, even
when the mask is `-1`.

The caller maps validated records to **current** function node numbers.
Each hit must cover a previously successful body check and all dependencies
of that check, including the summaries of callees and recursive groups.

    let known = new_buf(int, a.count + 1)
    let masks = new_buf(int, a.count + 1)
    masks[n] = saved_mask
    known[n] = 1
    let f = check_own_reuse(&t, &mut g, &a, &ty, &known, &masks)
    let hit = own_restored(&f, n) and own_carrier(&f, n) == saved_carrier

The serial [`check_own_partitions`](src/own.cf) drains a range's local
queue before publishing changed return masks to other ranges. Callers
within the range see the current local masks. See the
[queue cases](tests/test_result_queue.cf).

The incremental driver's [`module_ownership`](../driver/src/module_loans.cf)
can run active ranges concurrently on Linux. `LoanWave` freezes the
return masks for each round. Each batch has a private tree, symbols, types and
`Flow`. Workers return masks and the callees they consulted. The driver
registers those dependencies even for zero masks, then publishes changes
and reschedules readers until the masks stabilize. It checks initializers
in order before dispatching function checks and merging diagnostics in
source order. Parse errors or type diagnostics select the serial checker.

The `known` and `masks` buffers are read-only. Only a flag of 1 with a well-formed mask
skips both fixed-point inference and reporting. Missing or malformed records
trigger a recheck when the body is present. The caller can detach a validated
body before scope and type checking by setting `a.pc[n] = -1` and keeping its
signature. Check every detached node for a hit. A miss leaves the conservative
mask `-1` and no body to check. On a detached miss or a carrier mismatch,
discard the run and retry the front end with the complete tree.

`f.own_checked` counts bodies checked for diagnostics, `f.own_reused` counts
restored functions, and `f.own_inferred` counts distinct checked bodies in the
return-origin fixed point. Top-level statements always run outside these
counts. A hit restores only the function summary. Request a recheck to obtain
body-local `moved_at` and `exit_of` entries. See [the reuse tests](tests/test_reuse.cf).

## How it works

Each function becomes a graph of events (`Flow`). Liveness runs backwards, move state and
loans run forwards to a fixed point, and one last pass reports. Because "is it used again?" is
answered on the graph, `return`, `break`, `continue` and loops need no special cases, and
`s` is moved exactly when no later path uses it.

The forward solver visits pending blocks in the order the builder enters them.
This puts both arms of a branch before its join, even when the join has a
lower block number. Each block, including an empty one, is entered once during
construction. `bnext` links that order back to block 0 for another sweep.
Only control-flow edges propagate state. A first visit or a growing input
schedules the destination once, including on loop and error edges. Reporting
still uses block number order after all pending work has settled.

## Layout

- `src/own_diag.cf` defines diagnostics (E300 E301 E302 E303 E400 E401).
- `src/own.cf` contains the `Flow` builder, the liveness, move state and loan analyses,
  and the driver `check_own`.
- `src/own_probe.cf` contains test helpers.
- `tests/` contains the Coffee tests. The [corpus checker](../driver/tools/corpus.md) runs through
  ownership checking by default (`--stage own`).
  Use [`corpus --probe --stage own`](../driver/tools/corpus.md#probing-findings)
  to print each finding with its entry index, code, line and token.
  The [ported tests](../compat/README.md) exercise the former Rust cases in Coffee.

Run `tea test -j 1` from `coffee/own`.

## Mutable receiver aliases

For a method with a mutable receiver and a non-reference result, the checker
tests exclusive access after evaluating the arguments. If `q` copies an
`&mut Box` named `r`, calling `q.item.bump()` while `r` is still live on
that path reports E303, just like a direct field write. The call is legal
after the last use of `r`, including on a branch that returns before the
next use. See [nested paths](tests/test_nested_paths.cf) and the detached
method case in [summary reuse](tests/test_reuse.cf).

## Reborrowed fields

The checker follows each reborrow back to its original storage. Each
field path is relative to the previous borrow. If `p` borrows `owner.n`
and `q` borrows `*p`, a write to `owner.n` conflicts until the final use
of `q`. Writing `owner.other` is independent. The same check runs on
references rebuilt after `await`. [Tests](tests/test_reborrow_conflicts.cf)
cover copied names, loops and argument evaluation. A nested value argument
can finish reading before the outer call. Two conflicting references
passed to the same call still produce E401.

## Forwarded mutable arguments

When a free function can return a reference from several arguments, the
exclusive access check follows each input selected by the return mask
through nested calls.

For example, if `q` copies `r` and `relay(q)` returns its input, passing
`relay(q)` to a mutating procedure checks for live aliases of `q` after
argument evaluation. Using `r` afterwards gives E401. Reading `r` for the
last time in a later value argument and then continuing with `q` is valid.
This applies to source procedures and imported mutable class parameters.
The [regression tests](tests/test_forwarded_mut.cf) also cover projected
loans and moves during argument evaluation. For a conditional choice
between two references, a live alias of either input gives E401 at the
outer argument. Inputs excluded by the mask do not trigger this check.
The [reuse tests](tests/test_reuse.cf) check the same diagnostic and token
with a detached body. Unknown masks and inputs beyond the 60 explicit
bits do not identify bindings for this check.

## Reborrowing a mutable string field

If a local holder stores `r: &mut str` in `h.p`, passing `&mut *h.p` to
a mutating function can replace the text. A shared view of that text
used after the call gives E401. Reading the view for the last time before
the call is valid. The check uses the current loans of the selected field,
so replacing the field changes which aliases conflict. A distinct string
in a sibling field does not interfere. See the [field cases](tests/test_reborrow_mut.cf)
and the [detached relay](tests/test_reuse.cf).

## Cloning into an aggregate field

For `b.inner = clone a.frame.inner` and `Frame(inner=clone a.frame.inner)`,
a later reborrow of `b.inner.p` uses the loans of `a.frame.inner.p` at
the time of the clone. An independent borrow in `a.frame.inner.q` stays
usable. A conditional store keeps the possible origins from both branches.

When a field contains a resource returned by a call, its origin mask
applies to that call's inputs. Without a summary, all inputs to that call
remain possible. See the [clone store tests](tests/test_clone_store.cf)
and the [detached resource factory](tests/test_reuse.cf).
