# Creating and removing a directory

`std.fs.create_dir(path: &str) -> bool` creates one directory and returns
`True` only when this call created it. The parent must already exist.

```coffee
from std.fs import create_dir, remove_dir

def main() -> int:
    if not create_dir("output-咖啡"):
        return 1
    if remove_dir("output-咖啡"):
        return 0
    return 2
```

Existing files and directories, missing parents, empty paths, embedded NULs
and operating system errors all return `False`. No parent directories are
created. Unix requests mode 0777 subject to the process umask. Windows
converts UTF-8 to UTF-16 and passes default security attributes to
`CreateDirectoryW`. Invalid UTF-8 fails conversion on Windows.

## Removing an empty directory

`std.fs.remove_dir(path: &str) -> bool` requests removal of one empty directory.
It returns `False` for empty paths, embedded NULs, missing paths, ordinary
files, nonempty directories and OS errors. It never enumerates or deletes
children. The OS checks emptiness during removal.

Linux uses `unlinkat` with `AT_REMOVEDIR`. macOS and FreeBSD use `rmdir`.
Windows converts UTF-8 to UTF-16 and calls `RemoveDirectoryW`. A successful
request on Windows can remain pending until the last open handle closes.
Directory links follow native rules. For example, Windows can remove a
junction without deleting the target directory or its contents.
