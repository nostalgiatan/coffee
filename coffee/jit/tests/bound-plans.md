# Checked integer bindings under contention

`cfjit_call_bound_i64v` validates the caller's binding against the live
context, generation, export row and signature on every invocation. A binding
does not own an address or extend the module's lifetime between calls.

The [scope analysis](../src/scope_affine.cf) can prove that a pure scalar
export is a constant, a unary affine expression or one binary operation
followed by an affine expression. A checked two-argument binding can also
fold constant offsets on either input before one binary operation. The
proof rejects shared input chains, trailing instructions and reversed
subtraction. Scope callbacks keep using guest code for these new plans. The [bound dispatcher](../src/bound.cf)
uses that generation's proof while holding the registry lock. It reserves
the entry, reads all inputs before writing the result, and releases the
reservation before unlocking. This saves one lock acquisition and one
unlock. No guest code, allocation or host callback runs in this shortcut.
Integer operations use Coffee's wrapping arithmetic. A writer sees the
complete call or invalidates the binding before dispatch.

Promotion, trace builds, unsupported expressions, linked imports and
side effects retain the normal execution path. A promotion still counts
the triggering invocation and runs scheduler work outside the registry
lock. Never invoke a guest address while holding this lock.

## Regression checks

From the repository root on Linux, set `SDK` to the extracted candidate
and run the following commands with a C compiler available for the host.

```sh
work=$(mktemp -d)
"$SDK/bin/coffee2" coffee/jit/tests/fixtures/bound_fixture.cf -j 1 -O1 --verify --emit-lib=runtime -o "$work/bound.cflib"
cc -std=c11 -O2 -I"$SDK/include" coffee/jit/tests/embed_bound.c -L"$SDK/lib" -lcfjit -o "$work/check"
LD_LIBRARY_PATH="$SDK/lib" "$work/check" "$work/bound.cflib"
```

The host checks both ordinary and managed contexts. It compares bound
results with by-name calls for extreme inputs, aliasing either argument,
and verifies that stateful lookalikes still update globals. It also checks
failed replacement, retained and stale bindings, the surviving binding
after unloading the original module, and calls after close.

Use [the contention probe](../tools/perf/contention.c) for concurrent
replacement and stable reads. Compare arities zero and one against the
four- and eight-argument controls. Wall time divided by total calls
measures inverse throughput. To measure the cost of a single call, keep
the reader count at one and report the batch size.
