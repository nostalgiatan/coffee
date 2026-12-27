# Regular file modification time

`std.fs.file_modified_ms(path: &str) -> int raises Error` returns the last
modification time in whole milliseconds since 1970-01-01 00:00:00 UTC.
The function rounds down. A timestamp one nanosecond before the epoch therefore returns `-1`.

```coffee
from std.fs import file_modified_ms

def changed_since(path: &str, previous_ms: int) -> bool raises Error:
    return file_modified_ms(path)? != previous_ms
```

Empty paths, embedded NULs, missing files, nonregular files and failed
metadata queries raise `IoCode.Open`. Invalid or out-of-range timestamps
raise a conversion error. No file contents are read. Unix follows symbolic
links. Windows rejects reparse points, matching `file_size`.

Filesystem precision varies. Multiple writes may have the same timestamp,
and tools can restore a previous timestamp. Equal timestamps do not prove
that the file contents are unchanged.
