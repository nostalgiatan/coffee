# Creating and removing a directory

`std.fs.create_dir(path: &str) -> bool` creates one directory under an existing parent. It returns `True` only if this call created the directory.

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

## Creating missing parents

Use `std.fs.create_dir_all(path: &str) -> bool` to prepare an output directory
without starting a shell. It returns `True` if the full path resolves to a
directory, including when that directory already exists.

```coffee
from std.fs import create_dir_all

def prepare_reports() -> bool:
    return create_dir_all("output/咖啡/reports")
```

The function creates one prefix at a time using the same permissions as
`create_dir`. It accepts a directory created by another caller. An ordinary
file in the way causes failure and keeps its contents. Empty paths and
embedded NULs are rejected before any creation. On a later failure, earlier
directories remain in place.

Use `/` on all four platforms. Windows also accepts backslashes. Drive
prefixes and UNC server/share names are skipped during creation. Windows
device and extended namespace paths are unsupported. On Unix a backslash
is part of the name.

The OS resolves links, `.` and `..` in the original path. A link or parent
component can lead outside the starting directory. Use trusted paths when
the location matters.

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
