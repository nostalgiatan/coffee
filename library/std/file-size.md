# Querying file length

`std.fs.file_size(path: &str) -> int` returns the logical length of a regular
file in bytes. The function returns zero for an empty file. A missing file, directory, device,
empty path, embedded NUL, metadata error or length outside the signed 64-bit
range returns `-1`.

```coffee
from std.fs import file_size

def is_empty_file(path: &str) -> bool:
    return file_size(path) == 0
```

Each query obtains the type and length together without reading file contents.
Sparse files include holes in their length. Virtual files may report zero
even when reads produce data. The result can change immediately. Use
`read_file_limited` to enforce a byte limit during a read.

Linux uses `statx`, macOS requests the data fork length through `getattrlist`,
and FreeBSD uses `stat`. These calls follow symbolic links. Windows converts
UTF-8 to UTF-16 and calls `GetFileAttributesExW`. It returns `-1` for reparse
points, including symbolic links, because the query describes the link itself.
