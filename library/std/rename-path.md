# Renaming files and directories

`std.fs.rename_path(source: &str, destination: &str) -> bool` asks the operating system to rename the path in one operation. Include the final name in the destination path.
Close writers first. A successful call can **replace an existing file**.

```coffee
from std.fs import rename_path

def publish() -> bool:
    return rename_path("report.new", "report.txt")
```

For distinct paths on the same filesystem with sufficient permissions,
the following rules apply to ordinary files and directories.

| Source | Destination | Result |
| --- | --- | --- |
| File or directory | Missing, parent exists | Rename, including directory contents |
| File | File | Replace the destination |
| File | Directory | Fail |
| Directory | File or nonempty directory | Fail |
| Directory | Empty directory | Replace on Unix, fail on Windows |

The function returns `False` for empty paths, embedded NULs, missing sources
and native failures. It never creates parents or falls back to copying and
deleting across volumes. Aliases, links, open handles and permission checks
follow the host OS. No separate destination deletion is performed.

Linux uses `renameat2` with zero flags and requires kernel support for that
call. macOS and FreeBSD use libc `rename`. Windows converts both UTF-8 paths
to UTF-16 and uses `MoveFileExW`. Only file moves request
`MOVEFILE_REPLACE_EXISTING`. Directory moves require a free destination.

## Cross-compilation

From the repository root with an existing work directory, build a static
Linux executable and a Windows executable for the same test.

```bash
coffee2 library/std/tests/test_rename_path.cf -I library -j 1 --verify --target=aarch64-linux --static --no-cc -o work/rename-linux
coffee2 library/std/tests/test_rename_path.cf -I library -j 1 --verify --target=x86_64-windows --no-cc -o work/rename.exe
```
