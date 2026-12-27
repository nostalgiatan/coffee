# File length and modification time

`std.fs.file_metadata(path: &str) -> FileMetadata raises Error` reads a regular file’s size and modification time in one native metadata query.

```coffee
from std.fs import file_metadata

def changed(path: &str, size: int, stamp: int) -> bool raises Error:
    let current = file_metadata(path)?
    return current.size != size or current.modified_ms != stamp
```

- `size: int` is the logical length in bytes.
- `modified_ms: int` is the signed Unix time in milliseconds, rounded down.
  A negative timestamp is valid.

Invalid paths, nonregular files, missing fields, unrepresentable lengths
and lookup failures raise `IoCode.Open`. Timestamp conversion uses the same
range checks as `file_modified_ms`. Unix follows symbolic links. Windows
rejects reparse points.

Use `file_size` or `file_modified_ms` when only one field is needed. Those
calls remain independent of failures converting the other field. A single
query does not lock the file or guarantee a consistent snapshot during
concurrent changes. Matching length and time do not prove equal contents.
