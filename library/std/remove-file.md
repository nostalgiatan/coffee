# Removing a file

Import `remove_file` from `std.fs`. The function borrows the path (`&str`). It returns `True` when the operating system accepts the removal. Close open writers first,
especially on Windows. The call never recursively removes a directory.

```coffee
from std.fs import remove_file

def discard(path: &str) -> bool:
    return remove_file(path)
```

An empty path, embedded NUL, missing file, directory or denied removal returns
`False`. The result does not distinguish these cases. On Unix the final symlink
itself is unlinked. Parent directories are resolved normally.

Windows uses the same UTF-8 to UTF-16 conversion as file opening. The
built-in PE linker binds `DeleteFileW` directly through Kernel32.
