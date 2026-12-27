# Storage of types

Every type has one storage description covering representation, size,
ownership and the rules for dropping and cloning a value. The compiler
computes it from the type alone in `src/storage.cf`. All stages use the
same table, so you can look up the representation of a `str` in one place.

## Principles

1. A value has the same representation in registers, variables, fields,
   arguments and results. Even intermediate values follow this rule. A
   comparison produces a `bool`, an `i8` holding 0 or 1. It never produces an `i1`.
2. `void` has no value or storage. Calls returning `void` produce nothing,
   so no stage needs a placeholder.
3. A handle is a single pointer. `str`, a class, an enum with payloads, `object` and the
   raw `buf` are each one `ptr`. What it points at is its *block*.
4. Ownership follows the type. Every type is `copy` (a bit copy is a copy), `move` (it
   has an owner and is dropped) or `borrow` (a reference).
5. Generic code has no storage. The compiler replaces `T` before looking
   up storage. When inspecting a `Name<A>`, the table substitutes its type
   arguments.

## The table

| type | value | size/align | block | own | drop | clone |
|---|---|---|---|---|---|---|
| `void` | none | 0/1 | | copy | nothing | bit |
| `bool` | `i8` | 1/1 | | copy | nothing | bit |
| `int(N)±` | `iN*8` | N/N | | copy | nothing | bit |
| `float(N)` | `f32`/`f64` | N/N | | copy | nothing | bit |
| `str` | `ptr` | 8/8 | NUL-terminated bytes | move | free | deep |
| `object` | `ptr` | 8/8 | C's | move | nothing | shallow |
| `buf` (raw) | `ptr` | 8/8 | malloc'd | move | free | never |
| `buf<T>` | `{ptr, i64}` | 16/8 | `len` elements | move | owned elements, then block | deep if elements permit |
| `[T]` slice | `{ptr, i64}` | 16/8 | borrowed elements | move | its elements | shallow |
| `[T; N]` | `ptr` | 8/8 | `N` elements | copy if `T` is, else move | its elements | deep |
| `(A, B)` | `{A, B}` | fields, natural alignment | | copy if all are, else move | its fields | deep |
| `&T`, `&mut T` | `ptr` | 8/8 | see below | borrow | nothing | shallow |
| `def(..) -> R` | `ptr` | 8/8 | code | copy | nothing | bit |
| class | `ptr` | 8/8 | parent fields, then own, natural alignment | move | destructor hooks, fields, then the block | deep if permitted |
| enum, no payloads | `i64` | 8/8 | | copy | nothing | bit |
| enum with payloads | `ptr` | 8/8 | `{i64 tag, payload}`, as big as the biggest variant | move | the live variant's fields, then the block | deep |

An aggregate that owns a raw buffer or a value with a destructor has clone mode `never`.
The [destructor rules](RULES.md#destructors) also apply when specializing a generic function.

`own` decides what `let b = a` means. Copy duplicates, move transfers (the source is gone),
borrow copies the pointer and owns nothing. The memory stage reads it from here.

## References

`&T` is a `ptr`. For a *handle* type (`str`, class, enum with payloads, `object`, raw `buf`)
the reference **is** the handle: a borrowed copy of the same pointer, so `&str` can go to C
as a `const char *` and `&Class` needs no second indirection. For every other type it points
at the place holding the value. `*r` reverses this. A writable `&mut str`
points to the slot holding the string pointer so a replacement updates the
owner. See [mutable strings](../ir/MUT_STR.md).

## String literals

An owned `str` has a byte length just before the NUL-terminated data. A literal can also
be passed to an `&str` parameter. Converting a C string with `p as str` makes a copy.

## Layout

Fields are laid out in declaration order, a parent's before the child's, each at its own
alignment, the whole padded to the largest alignment. `packed` classes with bit fields are a
separate layout and not described here. The size of a handle's block is `-1` when it is not
known statically (`str`, `buf`).
