# Portable finalizers at an ownership boundary

[Library](portable/release_fields.cf) · [Client](portable/client/release_client.cf) · [Wire format](../../../docs/reference/ir-object.md#portable-directory)

## What ships

A portable record can designate one signed, word-sized integer as a
resource handle. The application owns the operation that releases it.
The producer declares the operation without a body and uses the existing
destructor syntax after all fields.

```coffee
c def cf_release_Guard(value: int) -> void:

class Guard:
    tag: u32
    value: int
    def __drop__(self):
        cf_release_Guard(self.value)

c def dispose(take g: Guard) -> int:
    return 42
```

Build the library with `coffee2 guard.cf --emit-lib -o guard.cflib`. The client imports
`from guard import Guard, dispose of c` and must define a concrete
`c def cf_release_Guard(value: int) -> void` with a body. Link the client
with `-I guard.cflib` and the static linker for its target. Each supplied
resource class requires a binding, even if the client only constructs it.
The compiler checks names and signatures. The application must ensure that
the integer denotes a valid handle and that its release cannot fail.

## Why a selector

The writer accepts only that single call, with one direct `int` field.
It checks the complete source before stripping the signature and method
from the serialized bodies. The directory stores a version and a field
ordinal. The class name determines the symbol. The file contains no function
pointer, unrestricted callback name or destructor program.
The layout fingerprint includes the selector and class name and propagates
through parents. Use libraries from a trusted producer. The checksum and layout fingerprint
detect accidental mismatches only.

The index reconstructs a declaration for the normal ownership checker.
It rejects cloning a resource (E104). The type checker diagnoses a missing
or mismatched application binding (E115). The importer rejects collisions
between libraries. A standalone object, shared library or JIT entry built
directly from a resource-bearing file has no checked client and is rejected.

## Cleanup order

* A forwarded owner stays live in the caller. At each library return the
  materializer skips that owner and visits other takes in reverse parameter
  order. The portable body itself cannot issue a free.
* A non-null record invokes its binding while fields are live, visits owned
  fields in declaration order, then frees storage. Both caller glue and
  callee cleanup use the same lowering helper and target layout.
* The [client](portable/client/release_client.cf) observes 312 for a parent
  with handle 3 and children 1 and 2. It checks a consuming return, forwarding
  followed by explicit deletion, and a local error caught by the caller.
  The two children have a leading u32 and an owned string.
* PE marks the checked client definitions before selecting portable roots.
  A release binding may itself call a library function. Unrelated unresolved
  names still fail. ELF and Mach-O resolve live references at the final link.

## Regression checks and open boundaries

[Wire tests](test_portable_release.cf) change the ordinal to a second valid
integer, reseal the file and require body validation to fail. They also
cover malformed tags, invalid types, duplicate declarations and extra
statements. [Driver tests](../../driver/tests/test_portable_release.cf)
change the selected field between cached builds and cover an application
whose only reference to the binding comes from the library.

The [frame regression](portable/client/frame_client.cf) checks two live
owners, double cancellation, a failed wait and destruction while suspended.
The [edit test](../../driver/tools/check-optimizer.sh) removes and restores
the provider hook. The checked layout permits both versions. The client
exits 42 when all hooks ran in order and 43 when none ran. Replacing the
library with its C declarations alone must fail at all three suspensions
and preserve the last published executable.
[Shared cleanup tests](test_portable_cleanup.cf) verify that a join retains
the original owner and skips its release while dropping the others.

Future work includes arbitrary destructor bodies, checked fallible library
calls, shared-library
release providers and JIT unload while a returned owner is still live.
The current static binding needs no module reference count.
