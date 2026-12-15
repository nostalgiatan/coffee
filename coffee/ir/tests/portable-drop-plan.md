# Portable finalizers at an ownership boundary

Design proposal. Line references below use the `e62a873` snapshot. Keep rejecting portable classes with methods until
both sides of a transfer can invoke the same checked finalizer.

## Where cleanup runs today

* Native and runtime lowering uses a live flag. A move clears it in
  `lower.cf:3644–3655`. Scope exit visits owners backwards and drops
  only live values (3614–3642). Ordinary class glue calls derived then
  base hooks, visits owned fields in layout order and frees storage
  (3691–3706, 3744–3746, 3870–3875). The error path drains temporaries
  and pending values before unwinding to the handler mark or function
  boundary (2167–2197). Cancellation restores a typed owner in a release
  callback (`parser/src/coroutine.cf:159–176,646`). Resume empties the
  test frame slot (`test_async_owner.cf:12–16`).
* Portable production requires field-only records (`cflib_emit.cf:215–221`).
  After ownership checks it removes non-scalar take flags for lowering
  and rejects internal transfers before inlining (267–281, 318–343,
  378–393). A private body cannot consume an owner. The reader restricts
  nonzero internal modes to private shared integer calls
  (`portable_ir.cf:532–544`).
* The reader proves each forwarded result is an original matching taken
  parameter (374–383), checks layout markers, inserts release and verifies
  again (547–568). Each return skips that parameter and releases other
  takes backwards. Nested fields currently release **backwards** before
  parent free (429–480). This would change observable hook order.
  No error edge or suspended owner is represented by this return pass.

## Proposed first interface

Version the directory. Bind a record's optional private hook ordinal and
signature to its layout marker and imported type identity
(`cflib_index.cf:226,364`). Reject unsupported versions and mismatches.
Start with a synchronous, non-raising, non-escaping borrowed receiver and
void result. Require a dedicated verifier for this body. Forbid ownership
transfer, raw free, recursive cleanup, arbitrary host calls and suspension.
Keep external resource releases unsupported until a typed release binding
exists. Never serialize allocator addresses.

Generate one target-local drop routine per library digest and record.
Invoke the hook once while fields are live, recurse in native layout order,
then free once. Reject any hook-bearing record with an unknown version. Route both reader
cleanup and imported caller glue through this routine. Give the caller a
compiler-only binding that also roots the private hook when only a returned
value needs cleanup. Extend dependency traversal and cache identity for
these roots, including nested records. Preserve digest pins, body checks
and native receipt checks (`driver/src/portable_link.cf:7–51,54–80,103–123`).

At call entry transfer each accepted take exactly once. Before entry the
caller still owns pending arguments. On success reactivate only the
forwarded result in the caller. Claim and deactivate a live slot before
cleanup. On future error exits unwind only remaining live owners. A saved
frame owns its slot until resume or cancellation claims it exclusively.
Keep code resident until all owners and callbacks retire. Reject cross-library
raising, suspension and private take forwarding until explicit exit and
move metadata survives inlining and verification.

Gate with O0 and optimized tests for parent/first/second order (312),
forwarded versus consumed owners, rejected forged hook bindings, private
root retention, error before and after transfer, and resume versus cancel.
Count hooks separately from frees.
