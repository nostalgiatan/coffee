# Rebinding a borrowed string

```coffee
def append(mut text: str):
    text += "!"

def replace(slot: &mut str):
    *slot = "new"
    append(&mut *slot)

def main() -> int:
    let name = "old"
    replace(name)
    return len(name)
```

After replacement and append, the caller owns the final string and returns
its length, 4. You can pass a writable field such as `item.box.name` in
place of the local `name`.

## Representation and ownership

* The typer rewrites uses of `mut text: str` as dereferences. With an
  explicit `slot: &mut str`, write `*slot = value`.
  Indexing lets you read bytes. Even with a mutable reference, you cannot
  write individual bytes.
* A mutable reference points to the owner's string pointer. Lowering gives
  an addressed local a slot, uses the existing address for a field and
  forwards the original slot on reborrow. A shared `&str` still carries the
  text pointer. A shared view of a mutable reference loads the current text.
* Assignment evaluates the new owned value before releasing the previous
  string and storing the replacement. The caller keeps its drop obligation.
  Use `clone text` to retain the previous contents. Moving, deleting or
  returning the borrowed string as an owned value is rejected.
* The ownership checker protects a pending string read while a second
  operand runs. For example, `s + reset(s)` conflicts if `reset` takes
  `mut s: str`. A live shared view also prevents replacement through a
  forwarded mutable reference.

## Focused checks

* [Types](../types/tests/test_mut_str.cf) covers direct and explicit forms,
  writable targets, immutable references, invalid values and byte stores.
* [Ownership](../own/tests/test_mut_str.cf) covers moves, escapes, aliases,
  nested calls, read lifetimes and distinct owners.
* [IR](tests/test_mut_str.cf) runs six programs at optimization levels 0
  and 1 with the address and leak checks in `run_object`. Cases include
  repeated replacement, nested fields, forwarding, shared views and drops.
  [Mutable parameters](tests/test_mut_param.cf) and
  [automatic borrows](tests/test_auto_borrow.cf) cover adjacent behavior.
