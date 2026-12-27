# Copying a file to a new path

`std.fs.copy_file(source: &str, destination: &str) -> bool` creates a new file and copies the source file’s bytes into it. The source must be a regular file and the destination directory must already exist.

```coffee
from std.fs import copy_file

def backup() -> bool:
    return copy_file("notes.txt", "notes.backup")
```

The destination is created exclusively without truncation. Existing files,
including other names for the source, are refused. Empty paths and embedded
NULs are rejected. The source type check precedes opening the file. Use stable
paths because another process can change the source between those operations.

The copy reuses a 64 KiB buffer, retries short positive writes and reads
until EOF. It copies contents only. Permissions, timestamps and sparse layout
are not preserved. Concurrent source edits can affect the result.

`True` means the transfer and both closes succeeded. The destination is visible
during copying. A failure after creation can leave an empty or partial file.
The function does not unlink a path that another process might have replaced.
A `False` result alone does not tell the caller whether it owns the destination.
