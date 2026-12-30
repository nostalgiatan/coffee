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

Each OS thread starts with zero. A write changes only that thread's word.
Tasks sharing a thread share its value. Clear it with `set(0)` before
returning a pooled thread to another caller. The key never frees a stored
pointer and installs no thread-exit callback. Keep pointees alive until
the thread clears the value.

Keep one owner and borrow the key while using it. Join users before
closing or dropping it. Explicit close is idempotent and reports errors.
Drop attempts release on every remaining open key. Creation, closed-key
access, read, write and release errors use codes 10 through 14 respectively.
Library lookup and unload errors retain their [loader codes](dynlib.md).
