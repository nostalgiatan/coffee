# Thread-local words

`std.tls.ThreadKey` wraps Windows TLS slots or POSIX pthread keys. It
resolves the platform functions once per key through `std.dynlib` on
Windows, macOS and glibc Linux. It needs the system loader and a threaded
host. Creating a key does not start a thread.

```coffee
from std.tls import ThreadKey

def example() -> int raises Error:
    let key = ThreadKey.create()?
    key.set(42)?
    let value = key.get()?
    key.close()?
    return value
```

Each new key starts at zero on every OS thread, even when the OS reuses
a slot. A write changes only the calling thread's word. Tasks on the same
thread share that word. Before returning a pooled thread to another caller,
clear it with `set(0)` on that worker, including on error paths. Clearing
the key on the pool's coordinator leaves the worker's value intact.

The key stores a word and installs no thread-exit callback. If the word
holds a pointer, keep its target alive while the thread can read it.
Clear the word before releasing the target. Neither thread exit nor
key deletion releases the target for you.

Keep one owner and borrow the key while using it. Join users before
closing or dropping it. Explicit close is idempotent and reports errors.
On normal return or error propagation, scope exit attempts to release
an open key. Use explicit close when a release failure needs handling.

Creation, closed-key access, read, write and release errors use codes
10 through 14 respectively.
Library lookup and unload errors retain their [loader codes](dynlib.md).
