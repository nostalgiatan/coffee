# Loading a native library

Use `std.dynlib` when the library is optional or its path is chosen at
runtime. For a stable ABI known to the compiler, a `.cfc` declaration
keeps the argument types and calling convention in one place.

This example borrows one function address for the lifetime of its owner.

```coffee
from std.dynlib import Library

def process_id() -> int raises Error:
    when target.os == "windows":
        let lib = Library.system("kernel32.dll")?
        let address = lib.symbol("GetCurrentProcessId")?
    else:
        when target.os == "macos":
            let lib = Library.system("libSystem.B.dylib")?
        else:
            let lib = Library.system("libc.so.6")?
        let address = lib.symbol("getpid")?
    return int(u32(call_addr(address)))
```

## Choosing a library

Only load trusted code. Opening a library can run its initializers.
`Library.open(&path)?` requires an absolute path. Windows accepts
drive-qualified UTF-8 paths and searches the DLL's directory and System32
for dependencies. POSIX targets use immediate, local symbol resolution.

`Library.system(&name)?` accepts an ASCII basename with letters, digits,
periods, hyphens, underscores and plus signs. Leading periods and path
separators are rejected. Include the platform's real filename.

| Target | Lookup |
| --- | --- |
| Linux | The dynamic loader resolves the soname using its normal search rules, including environment overrides. Build a dynamically linked program with glibc 2.34+ for a self-contained libc loader interface. |
| macOS | Opens the named library in `/usr/lib` through dyld. |
| Windows | Uses `LOAD_LIBRARY_SEARCH_SYSTEM32`. |

## Lifetime and errors

Keep the owning `Library` live until the last call and any library-owned
cleanup or callbacks finish. A symbol is a raw integer address. It does
not hold a loader reference, track moves or validate the function signature.
Use the correct native ABI. Avoid concurrent close and use.

Leaving scope releases the handle on both success and error. Use
`lib.close()?` for early release with a reported error. An explicit close
consumes the handle even if the loader reports an error. A repeated close
on that object is a no-op. Other independently opened handles stay valid.

| Error code | Meaning |
| --- | --- |
| 1 | Invalid path, basename or symbol spelling |
| 2 | Failed to load the library |
| 3 | Missing symbol or null address |
| 4 | Symbol lookup after close |
| 5 | Explicit close failed |

See [the host tests](tests/test_dynlib.cf) and the
[Linux HTTPS client](src/platform/linux/https.cf) for usage.
