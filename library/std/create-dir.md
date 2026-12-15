# Creating a directory

`std.fs.create_dir(path: &str) -> bool` creates one directory and returns
`True` only when this call created it. The parent must already exist.

```coffee
from std.fs import create_dir

def main() -> int:
    if create_dir("output-咖啡"):
        return 0
    return 1
```

Existing files and directories, missing parents, empty paths, embedded NULs
and operating system errors all return `False`. No parent directories are
created. Unix requests mode 0777 subject to the process umask. Windows
converts UTF-8 to UTF-16 and passes default security attributes to
`CreateDirectoryW`. Invalid UTF-8 fails conversion on Windows.
