<a id="本地安装-coffee-标准库"></a>

# Install the Coffee standard library locally

[简体中文](tea-std-install.zh-CN.md)

Use `tea std install --from PATH --to PATH/std` to copy a local standard
library into a new package directory. Supply both options in either order.
Tea prints the dependency entry to add to your project and leaves both
the source package and your project's `coffee.toml` unchanged. Tea runs
offline and writes no files to a global package directory.

<a id="在独立项目中使用"></a>

## Use the library in a standalone project

Put `tea` and the matching `coffee2` on your `PATH`. Make sure your
version of Tea supports `std install`. Start in the Coffee repository
root. The commands below create `work/hello`, which must be a new
directory. Stay there for the rest of the example.

```sh
STD="$PWD/library/std"
mkdir -p "$PWD/work"
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
mkdir work/hello && cd work/hello
mkdir src tests
tea std install --from "$STD" --to vendor/std
```

Create `coffee.toml` in the new project. If your project already has a
`[dependencies]` section, add just the `std` entry to that section.

```toml
[package]
name = "hello"

[dependencies]
std = "vendor/std"
```

Save the program as `src/main.cf`.

```coffee
from std import println
from std.numbers import format_int

def main() -> int:
    println(format_int(42))
    return 0
```

Save the test as `tests/number.cf`.

```coffee
from std.numbers import format_int

def main() -> int:
    if format_int(42) == "42":
        return 0
    return 1
```

Check the dependency path, lock the dependency, then build and test the
project.

```sh
tea deps
tea lock
tea check --locked
tea build --locked -O1 -j 1
./target/build/hello
tea test --locked -j 1 tests/number.cf
```

`tea deps` should list `std -> vendor/std/src`. The program should print
`42` and the test should pass. The [lockfile](tea.md#tea-lock) records
content digests for the library's manifest and source files.

Builds and tests now use the copy in your project. You can omit `-I`.
If you have other search directories, see the
[local dependency rules](tea.md#local-dependencies-and-tea-deps) for
search order and package name conflicts.

<a id="路径和内容"></a>

## Paths and package contents

**Source.** Point `--from` at the package root containing `coffee.toml`
and `src/`. The manifest must declare `name = "std"` under `[package]`,
and `src/std.cf` must be a nonempty regular file. Leave `[dependencies]`
empty or omit it. Tea rejects regular dependencies because a relative path
could resolve to a different package after the copy. The library's test
dependencies and include paths stay in its manifest and apply only to the
library's own project.

**Destination.** Give `--to` the full package path, such as `std` or
`vendor/std`. The last component must be `std`. Tea appends `/src` to
dependency paths, and the compiler recognizes the library by the `std/src`
suffix. Choose a destination outside the source package. Tea creates
missing parent directories and rejects a path that uses `..` after a
missing directory.

**Path syntax.** Both options accept absolute paths and paths relative to
the current working directory. Use printable ASCII. If a relative path
starts with a hyphen, prefix it with `./`. Tea rejects paths containing
`://`. The destination must fit in a double-quoted Tea string. Spaces,
apostrophes and `#` are valid. Double quotes and backslashes are invalid.

Tea resolves a relative dependency path from the directory containing
the manifest that declares it. If you run the installer from another
directory, adjust the printed path before adding it to `coffee.toml`.

**Files copied.** Tea copies the root `coffee.toml` and all `.cf` and
`.cfc` files under `src/` byte for byte. It preserves the directory
structure down to 64 levels below `src/` and rejects deeper trees.
It skips `target` and `.git` at every level. Examples, tests,
documentation and build artifacts at the package root stay behind.

Tea rejects symbolic links in path components, in place of the manifest
or anywhere it traverses under `src/`. It also rejects special files such
as FIFOs.

<a id="防覆盖和失败处理"></a>

## Overwrite protection and failures

The installer requires Linux and a filesystem that supports `statx` and
`renameat2(RENAME_NOREPLACE)`. Tea reads and validates the source files
in memory, writes them to a new private staging directory under the
destination's parent, then renames that directory to `std`. The rename
fails if the destination already exists, even if it's an empty directory
or a dangling symbolic link.

To upgrade, install into a fresh path such as `vendor/v2/std`. Verify the
copy before switching the dependency in your project.

| Exit status | Meaning |
|---|---|
| `0` | Installation succeeded. |
| `1` | Package validation or a filesystem operation failed. |
| `2` | The arguments or the destination path format were invalid. |

On failure, Tea tries to remove the files it staged. It may leave newly
created parent directories in place. If the process is killed, you may
also find a `.tea-std-<pid>` directory. Use stable local directories and
avoid editing source files or replacing directories during installation.

The installer checks the package structure. Build and test your project
to verify that the library compiles and works as expected. For unchanged
input, repeated installations reproduce the same paths and file contents.
Tea does not preserve timestamps, permissions or ownership, and it records
no separate version or download source.

See the [command](../../coffee/tea/src/cmd_std.cf),
[filesystem operations](../../coffee/tea/src/std_files.cf),
[standalone project test](../../coffee/tea/tests/test_std_install.cf)
and [edge case tests](../../coffee/tea/tests/test_std_install_edges.cf).
