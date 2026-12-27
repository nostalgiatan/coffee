# Shared integer arguments in private CFL2 templates

Alongside scalar parameters, a private template can declare an explicit
`&int`. The type variable still binds to `int` or `bool`. The caller passes
a named shared reference, which the helper reads explicitly.

```coffee
def pick<T>(take x: T, n: &int, take y: T) -> T:
    if *n > 0:
        return x
    return y

c def choose(n: &int, a: int, b: int) -> int:
    return pick(a, n, b)

c def positive(n: &int) -> bool:
    return pick(True, n, False)
```

Only `choose` and `positive` appear in the generated descriptor. Both
anonymous instances carry shared mask 2 for their second parameter.
The boolean instance also carries boolean mask 261 for the first and
third arguments and the result. The producer uses the queued declaration
and its specialization environment to recover the instance ID. Inlining can
eliminate a call, but each retained instance still takes a pointer.
The example reads through that pointer with an integer load.

The producer permits these calls only to private instances. CFL2 stores
anonymous bodies without template provenance. The reader checks the
anonymous target's signature and body, and checks each borrowed argument
against the caller's entry parameters. A record, string, field address,
mutable reference or scalar cannot fill a shared integer slot. A [shared `&T`](test_portable_generic_ref_param.cf)
can specialize to `&int`. Repeated positions must agree, including calls
that reorder the arguments through another specialization. A [private boolean borrow](test_portable_bool_borrow.cf) from a named
local or parameter can be reduced to a scalar if all its uses are direct
dereferences. It never occupies an integer borrow slot. Mutable references,
inference of a reference for bare `T` and exported templates are rejected.

The encoding uses existing CFL2 signature bits. Readers that reject all
internal calls with borrow masks require an update to load these bodies.
For those readers, keep the helper scalar and explicitly read `*n` in
the caller when that matches the intended behavior.

Run the [focused test](test_portable_generic_borrow.cf) from `coffee/ir`
with `tea test --compiler "$B/coffee2" -j 1 tests/test_portable_generic_borrow.cf`.
It checks instance signatures and loads, selective reading, reordered
borrows through a second template, and invalid calls with intact checksums.
