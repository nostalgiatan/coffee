<a id="tea-参考"></a>

# Tea reference

[简体中文](tea.zh-CN.md)

Tea takes a binary dependency's module name from its `.cflib` filename.
Names are case-sensitive. Each name must map to one dependency key across
the selected graph, even if the libraries export different symbols.
See [Tea's example](../../coffee/tea/README.md).

## Check an installation

Use `tea --version` and `coffee2 --version` to compare tools. Both should report `0.13.1` for this release. The Linux SDK's `cfjit`, `cfld`, `cflsp` and
`cfprof` also print their name and version with `--version`. For a list of commands on this host,
run `tea --help`. Both `tea help build` and `tea build --help` describe one
command. Options after `tea run --` belong to the program.

The published v0.13.0 SDK lacks `tea toolchain` and `tea build --native-lib`.
For side-by-side installs, use the [native manager](../../coffee/tea/toolchain/README.md)
from the 0.13.1 SDK. Its launcher handles `tea toolchain`
even when the selected SDK is older. Run `tea toolchain which tea` to locate
the Tea executable that handles project commands. Check `tea help build`
for `--native-lib` before building [libtea](../../coffee/tea/lib/README.md).

On Linux and macOS, `tea doctor` lists the tools on `PATH` and checks for a readable
`std.cf` in the working directory's library or the SDK of the selected
`coffee2`. Linux follows compiler symlinks. On Windows, Tea looks for the compiler beside
`tea.exe` and checks the project or SDK library. A missing compiler or library
returns 1. Other tools are optional. This checks paths and permissions
without starting a compiler or reading `coffee.toml`. Explicit project
dependencies and `-I` paths can still select another copy of `std`.

For `tea build --lib`, Tea stages the new `.cflib` and checks its index
before replacing a previous build. An empty, missing or malformed index
makes the build fail even when a custom compiler exits successfully.

## Machine-readable tests

Run `tea test --json -j 1` on Linux, macOS or Windows. Select files
explicitly to control the report order. All three platforms support
`--cache`. Linux also supports multiple workers.
Each selected file produces a single JSON line in report order. Example
from `coffee/sema` with `tea test --json tests/test_module_identity.cf`.

```json
{"file":"tests/test_module_identity.cf","status":"success","exit_code":0,"cached":false,"output":""}
```

`status` is `success`, `exit`, `compile` or `missing`. `exit_code` is
null for a failed compilation or a missing result. `output` holds the
escaped tail of the run or compiler log, at most 30 lines from the last
16 KiB. `cached` reports test reuse. The process still exits nonzero if
a test fails. Windows preserves the full unsigned process exit code.
Each record ends in LF. CR bytes from a test log are escaped and malformed
UTF-8 bytes are replaced with U+FFFD. Project setup errors can occur
before any result is available.

## Native libraries

Use `tea build --native-lib` with a project that exports C ABI functions.
Tea builds a host library in `target/build/` with Coffee's own linker.
On Linux, macOS and Windows the names are `lib<package>.so`,
`lib<package>.dylib` and `<package>.dll` respectively.

For example, run `tea build --native-lib --no-default-features --features frontend`
in [coffee/tea/lib](../../coffee/tea/lib/README.md) to expose tokens, syntax
nodes and parser diagnostics to a host. Select `tokens` alone for lexical
analysis. Check that `tea_abi_version()` returns 1, then inspect
`tea_capabilities()` before resolving optional functions.

## Portable libraries

On Linux, [`tea build --lib --shared --locked -j 1`](../../coffee/tea/README.md#build-a-linux-shared-library)
produces `<package>.cflib`, `<package>.cfc` and `lib<package>.so` in
`target/build/`. The declarations and the shared object come from the
same portable library. Use a native target and source dependencies.
Tea attempts rollback on publication errors. The three renames do not
provide an atomic update across a power failure.

On Linux, Windows and macOS, `tea build --lib` emits `target/build/<package>.cflib` for
[functions with scalar, borrow, fixed-array, string and nested class contracts](../architecture/cflib.md). To use a
file without its source, declare it under `[dependencies]`.

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
```

Import `from scale import scale of c`. The filename stem identifies the
module. `tea lock` records a SHA-256 digest. Builds, checks and the LSP
receive a file-valued `-I`. Omit `link` for the same static choice.
On Linux x86-64, AArch64 or RV64 with the full native toolchain, choose `link = "shared"`
for a [startup dependency](../../coffee/tea/README.md#shared-portable-libraries).
Run `tea lock` and `tea run --locked`. Deploy the executable alongside its
`lib<module>-<sha256>.so` files. The linker writes a `$ORIGIN` runpath.
Different libraries may use different modes. Conflicting modes for one
library fail resolution. Shared builds need the host glibc loader.
`check` and `lsp` read declarations without loading the library.
`build --lib`, `jit` and `prof` reject shared inputs.

Binary inputs use content hashes and do not support version constraints.
[Offline bundles](#rebuild-offline-with-dependencies) preserve their link modes.
Publish a closed library without external dependencies. A consumer can
still use other source packages.

## Select dependencies and features

The root `coffee.toml` can declare features and OS-specific local dependencies.

```toml
[features]
default = ["fast"]
fast = ["math"]
math = []
trace = []

[target.windows.dependencies]
io = "win_io"

[target.linux.dependencies]
io = "posix_io"
```

```bash
tea check --no-default-features --features trace
tea lock --target=x86_64-windows
tea lsp --locked --target=x86_64-windows --features fast
```

A feature enables its listed children. Tea expands each name once, checks
unknown names and emits enabled names in declaration order. `default` is a
group. Test the result with `when build.feature("math"):`. Explicit
`--features` accepts a comma-separated list. `test` and `lsp --test` also
enable `build.test`. Restart the server when changing this selection.

`build`, `check`, `run`, `test`, `lsp`, `deps` and `lock` accept selection
options. Target sections augment the ordinary dependency or test-dependency
table. Choose `linux`, `macos`, `windows`, `freebsd` or `none`. Regenerate
the lock when the selected graph changes. Use `check` or `lsp` for foreign
targets on native Mac and Windows hosts. An explicit target uses a whole
build on Linux. `pack --deps` rejects conditional sections and feature
tables until the bundle records their selection.

## Deploy a shared application on Linux

```sh
tea deploy target/build/client --write-manifest client.manifest
# Check providers stored separately against the independent manifest.
tea deploy target/build/client --check --providers ../providers --manifest client.manifest
tea deploy target/build/client --to ../release --with-manifest --manifest client.manifest
tea deploy --verify ../release --manifest client.manifest
tea deploy --pack ../release --to client.cfd --manifest client.manifest
tea deploy --unpack client.cfd --to ../installed --manifest client.manifest
```

The [Linux deployment archive](../../coffee/tea/README.md#transfer-a-deployment-as-one-file)
carries the executable, its direct shared providers and the inventory.
Unpacking checks the archive and stages the complete directory before
publication. Keep the external manifest separate from the archive. The
destination machine must support the executable's target and loader.

`--with-manifest` adds `coffee.deploy` to the same directory publication.
`tea deploy --verify DIR` checks that directory offline, including the single
executable, providers, bundled inventory and absence of extra files. Use an
independent `--manifest FILE` to detect replacement of the entire set.

The [optional manifest](../../coffee/tea/README.md#pin-a-release-for-offline-deployment)
pins the executable and direct providers by name and SHA-256 in loader order.
Create it once after a trusted build and keep it separately. A mismatch
stops publication before staging. Omit both manifest options to check only
the ELF and provider constraints.

[Deployment](../../coffee/tea/README.md#publish-or-check-a-shared-linux-application)
checks the executable's `$ORIGIN` run path, required Coffee libraries and
their SHA-256 names without executing them. The destination must be new.
Tea stages the verified files together and uses a no-replace rename.
That gives atomic visibility. A power loss can still lose data.
Use symlink-free paths and at most 32 MiB combined. Providers cannot
have their own `DT_NEEDED` entries. The client may also use
`libc.so.6` and `libm.so.6`. System library resolution is outside the check.

## Project commands

Tea manages the Coffee project in the current directory. The
[command dispatcher](../../coffee/tea/src/main.cf) selects the implementation
for each command.

```
tea <command> [options]
```

This reference describes Linux unless it says otherwise. The
[Windows x86-64 preview](../../coffee/platform/windows/README.md) supports
`toolchain`, `init`, `deps`, `doctor`, `fmt`, `lock`, `update`, `recover`, `pack`, `pack --deps`, `unpack`,
`check`, `build`, `run`, `test` and `lsp`.

On macOS, Tea supports `toolchain`, `init`, `deps`, `doctor`, `fmt`, `lock`,
`check`, `build`, `run`, `test` and `lsp`. Use `-j 1` on both hosts.

- Windows Tea resolves local Coffee dependencies and checks their version
  requirements. It looks for `coffee2.exe` and `cflsp.exe` beside `tea.exe`.
  It compiles the whole program in one process and writes
  `target/build/<project>.exe`.
- Pass paths to `fmt` or omit them to scan `src/` and `tests/`. On Windows, `test` compiles and runs
  `tests/*.cf` or the relative paths you supply, one at a time. Only
  `-j 1` is supported. Each test process has a 600-second timeout.
  Pass `--cache` to reuse verified successes between runs.
- Static `.cflib` inputs work with `check`, `build`, `run` and `test`. Use `-j 1` on Windows and macOS. `--debug` and shared `.cflib` deployment require Linux.

<a id="命令"></a>

## Commands

| Command | Purpose |
|---|---|
| [`doctor`](#check-an-installation) | Locate installed tools and the standard library. |
| [`init [NAME]`](#start-a-project) | Create a manifest, a program and a test in the current directory. |
| [`lock [--check]`](#tea-lock) | Write the local dependency lock or verify it without changing it. |
| [`pack [--deps] --to FILE`](#transfer-a-source-package) | Archive one source package or include its local source dependencies. |
| [`unpack FILE --to DIR`](#transfer-a-source-package) | Verify an archive and extract it into a new directory. |
| [`update NAME --path PATH [--test] [--sha256 HEX]`](#switch-local-dependencies-with-tea-update) | Switch to a local package or portable binary and refresh the lock. |
| [`recover`](#tea-recover) | Recover an interrupted `tea update` in the current directory on Windows. |
| [`lsp [--test] [--locked]`](#tea-lsp) | Start the language server with the project's search paths. |
| [`check [--json] [--locked]`](#tea-check-and-tea-fmt) | Compile and verify the project entry without linking or keeping build artifacts. |
| [`fmt [--check] [PATH...]`](#tea-check-and-tea-fmt) | Format the named sources or list files that need changes. |
| [`std install --from DIR --to DIR/std`](tea-std-install.md) | Install the standard library offline without overwriting an existing destination. Print the local path for `[dependencies]`. |
| [`deps [--test]`](#local-dependencies-and-tea-deps) | Validate local dependencies. List packages and source directories in search order, then native libraries in static link order. |
| [`test`](#tea-test) | Run the tests in `tests/` or select individual files. |
| [`build`](#tea-build-and-tea-run) | Compile the entry from `coffee.toml` to `target/build/<package>`. |
| [`run`](#tea-build-and-tea-run) | Build and run the program, passing it the arguments after `--`. |
| [`jit`](#tea-jit) | Produce a `.cflib` module with `coffee2 --emit-lib=runtime`, then generate and run machine code in memory with `cfjit`. |
| [`prof`](#tea-prof) | Sample a native program or JIT-generated code with `cfprof`. |

<a id="新项目"></a>

## Start a project

Start in an empty directory. On Linux, this pure Coffee example needs
only `tea` and `coffee2` on `PATH`.

```sh
tea init hello
tea lock
tea fmt --check
tea check --locked
tea test --locked -j 1
tea run --locked -j 1
```

[`tea init`](../../coffee/tea/src/cmd_init.cf) uses the current directory's
name by default. If the name is invalid, it falls back to `app`. An explicit
name must contain 1 to 255 ASCII letters, digits, underscores or hyphens.
It cannot start with a hyphen.

Tea creates `coffee.toml`, `src/main.cf` and `tests/test_main.cf` in the
existing directory. It leaves other files alone and refuses to overwrite
any of the three paths. Tea attempts to roll back a failed creation.
An abrupt termination can leave a partially initialized project.

## tea lock

[`tea lock`](../../coffee/tea/src/cmd_lock.cf) resolves all local dependencies
from a nonempty `coffee.toml` and writes a deterministic SHA-256 inventory
to `coffee.lock`. Commit both files together. Regenerate the lock only
when you intend to accept dependency changes. Tea leaves an identical
lock untouched. It writes a new lock in the current directory and publishes
it with a single rename.

- Run `tea lock --check` to verify the lock. Pass `--locked` to `check`,
  `build`, `run`, `test` or `lsp` to verify it before the command starts.
  If the lock is missing, corrupt or stale, Tea exits with status 1 without
  changing it. Without `--locked`, these commands resolve dependencies
  from local manifests.
- The first line of the lock is `coffee-lock 1 sha256`. Each subsequent
  line lists a hexadecimal digest, an entry type and a path, in that order.
  Paths can contain spaces. Tea hashes the original manifest bytes, so
  even editing a comment invalidates the lock. Relative paths stay relative.
  You can move the project together with its dependencies if you preserve
  the directory layout.
- Tea records the root and dependency manifests, the
  `.cf`, `.cfc`, `.o` and `.a` files under each dependency's `src/`, and
  the declaration and selected object or archive for each local C library.
  Within each directory, Tea sorts filenames by byte value and rejects
  links and special files in source trees. The lock includes test-only
  dependencies. Only tests and `tea lsp --test` receive those search paths.
- You can edit the root project's sources freely. The lock excludes
  extra `-I` paths, the contents of
  `include` directories, system libraries or the toolchain itself. It
  detects changes to local inputs but cannot recover missing packages
  or authenticate their origin. Keep dependencies stable during a build.
  To carry the standard library offline, use
  [`tea std install`](tea-std-install.md).

Windows and Linux use the same lock format and checks for local Coffee
sources. Both support `tea lock`,
`tea lock --check` and the five uses of `--locked` above. Preserve path
spellings, line endings and source files for every platform. Paths recorded
for source files must use printable ASCII. The project root itself can
contain Chinese characters. Windows rejects native library dependencies
and any reparse points it detects. It checks the existing file before
writing and replaces it in the same directory. See the
[cross-platform lock tests](../../coffee/tea/windows/tests/check-lock.sh).

<a id="tea-check-与-tea-fmt"></a>

## tea check and tea fmt

`tea check [--json] [--locked] [-I dir]... [--compiler path] [-j N]` uses the build
entry and the project's search paths. It passes
`-O0 --verify --emit-obj -o /dev/null` to the compiler. This checks syntax,
types, ownership and IR, then generates and discards object code. Run
`tea build` to catch link errors such as unresolved symbols.

Use `tea check --json` for [one JSON object per source error](cli.md#source-diagnostics).
A successful check prints no records. Invalid arguments, project errors
and some compiler failures still use text. Always inspect the exit status.

[`tea fmt`](../../coffee/tea/src/cmd_fmt.cf) accepts files and directories
on Linux, macOS and Windows. With no
path it walks `src/` and `tests/` under the working directory. It skips
links, hidden entries, nested packages and folders named `target`,
`node_modules`, `dist` or `build`. Pass a nested package explicitly to
format it. An empty scan or a recursion depth above 64 returns 1.

The formatter adjusts trailing whitespace, the final newline and spacing
around separators, brackets, assignments and return arrows. It preserves
indentation, line continuations, comments, strings and interpolations.
It leaves arithmetic operator spacing, named constructor arguments and
line wrapping alone.

Before writing, Tea tokenizes the result again. It compares tokens and
the starting column of each line's first token, and checks adjacency
where it affects generics and `?`. A lexer error or an inconclusive
comparison prevents the write. Use `tea check` for a full syntax check.

`tea fmt --check` prints one path per file that would change and writes
nothing. It returns 0 if every file matches, 1 for differences or processing
errors, and 2 for invalid arguments. When formatting in place, Tea replaces
each file atomically, preserves ordinary permission bits and rejects links
and special mode bits. If a later file fails, earlier changes remain.

## tea test

```
tea test [--locked] [--json] [--cache] [-I dir]... [--compiler path] [-j N] [file.cf]...
```

| Option | Meaning |
|---|---|
| `--cache` | Reuse verified successes. By default, Tea clears each selected test's old record, recompiles the test and runs it. |
| `-I dir` | Add a module search directory for `coffee2`. Repeat for more directories. |
| `--compiler path` | Select the compiler. The default is `coffee2` on `PATH`. |
| `-j N` | Run up to N tests concurrently. The Linux default is 4. |
| `file.cf` | Run only the named files. The default selection is `tests/*.cf`. |
| `--locked` | Verify [`coffee.lock`](#tea-lock) before scheduling any test. |

See [test results](#test-results) for exit codes and
[test output directories](#test-output-directories) for logs and timeouts.

<a id="测试结果缓存"></a>

### Test result cache

Use `--cache` for tests with stable inputs whose entire execution you can
safely skip. In `coffee/tea/examples/local/app`, run
`tea test --cache -j 1 tests/test_settings.cf` twice. Tea saves the first
successful result. A cache hit prints `ok (cached)`, counts as a pass,
skips both compilation and execution, and keeps the original logs.
Omit `--cache` to force a fresh run.

Windows and macOS share a [serial cache](../../coffee/tea/windows/serial_cache.cf)
for directory-based projects. Tea checks the compiler command, working
directory, tool binaries, test and include directories, manifests and
standard library sources. It verifies the executable, both logs and a zero
exit status on every hit. A fresh run records success only if inputs and
compiled outputs still match afterward. File-based includes, unsafe paths
and unresolved compilers force a fresh run. On Windows use the bundled
compiler or an absolute path ending in `.exe`. On macOS Tea follows
`PATH` for a bare compiler name. Keep cache directories local to one host.

On Linux each worker independently checks the invocation, inputs and recorded result.

1. Tea compares the project directory, the test's working directory and
   the test path. It also checks the paths and contents of Tea and the
   compiler, the ordered `-I` arguments and the value of `-j`.
2. It checks the manifests of the root project and resolved local
   dependencies, plus the test entry. It scans the entry directory,
   search directories, `library/std/src` and the compiler's SDK library for `.cf`, `.cfc`,
   `coffee.toml` and local link inputs (`.o`, `.a`, `.so` and `.so.*`).
   For `-I name.cfc`, it also checks the selected `name.o` or `libname.a`
   beside the declaration. Tea compares paths and contents. A new file
   that shadows another, a deletion or an edit that preserves timestamps
   invalidates the result. Even changes to unused files or to other tests
   in the same directory can trigger a rerun.
3. Finally, Tea checks the success record, a `status` file
   containing exactly `0`, a nonempty executable `bin` and the contents
   of both logs. A corrupt record, missing file or incomplete scan forces
   a fresh run. Tea replaces the record atomically only after compilation
   and execution succeed and a second check confirms that the inputs and
   compiler outputs stayed unchanged. Compile errors, test failures and
   timeouts are retried on the next run.

On Linux, [shared tests](../../coffee/tea/README.md#cache-a-shared-test-on-linux)
require both `--locked` and `--cache` for reuse. Tea checks the accepted
lock, static and shared inputs and the providers listed in the executable's
`DT_NEEDED` entries. It repeats the checks before saving a success. Loader
overrides (`LD_*`), missing or damaged libraries and unverifiable deployments
disable reuse. Other versions left beside the program do not invalidate it.

Use the cache only in trusted local directories and keep inputs stable
during the test. Tea does not track arbitrary environment variables,
programs launched by compiler wrappers, system libraries, external data,
time, network conditions or service state. A cache hit cannot replay side
effects such as file writes. Omit `--cache` if any of these matter.

On Linux [tests and JIT share a scanner](../../coffee/tea/src/cache_scan.cf) that
uses Linux directory descriptors, `statx` and `/proc/self/fd`. It needs
neither external tools such as `find` and `realpath` nor temporary file
lists. A cycle, an unreadable input or a directory deeper than 64 levels
disables reuse. Compilation and execution proceed as usual.

<a id="tea-build-和-tea-run"></a>

## tea build and tea run

On Linux, [`tea build --session`](../../coffee/tea/README.md#linux-build-sessions)
keeps a single compiler worker alive. It resolves dependencies and features
once. Wait for `R` on stdout, send `B` per build and check each reply
(`0` success or `1` failure). Send `Q` to quit. These are single bytes
without newlines. Restart after changing project configuration.

```
tea build [--lib [--shared] | --native-lib] [--locked] [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug]
tea run   [--locked] [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug] [-- program arguments...]
```

Both commands compile the file named by `[build] main`, which defaults to
`src/main.cf`. The output name comes from `[package] name` and defaults
to `a.out`. Use `-j N` to pass a positive worker count to the compiler.

For `tea run`, replace the placeholder after `--` with your program's
arguments. Tea passes them directly through `std.process.Command`,
preserving empty arguments and non-ASCII bytes. It returns the program's
exit status or 1 if compilation fails.

Tea passes the ordered search paths to the compiler driver on every
invocation. The driver validates its native build cache. With a content
manifest, it checks the compiler, working directory, full argument list,
sources, paths where the search found no file, and build outputs.
Reordering `-I` arguments or changing `-j` can trigger a rebuild.

By default, builds are incremental and cache one object per source file.
Use `--whole` to disable incremental compilation and compile the entire
program at once.

| Mode | Output directory | Object cache | Compiler options |
|---|---|---|---|
| Default | `target/build/` | `target/obj/` | `--align`, default optimization `-O1` |
| `--debug` | `target/debug/` | `target/obj-debug/` | `-g`, default optimization `-O0` |

## coffee.toml

Tea reads `coffee.toml` in the current directory. This example gives
builds and tests two shared search directories and adds `kit` for tests.

```toml
[package]
name = "ir"

[build]
main = "src/main.cf"
include = ["../ir/src", "src"]

[test]
include = ["kit"]
```

`[build] include` applies to builds and tests. `[test] include` adds
directories for tests only. Lists can span several lines. Comments start
with `#`. Tea turns these settings into `-I` arguments for `coffee2`.
The compiler does not read `coffee.toml` itself.

<a id="本地依赖与-tea-deps"></a>

## Local dependencies and tea deps

```toml
[dependencies]
settings = "../settings"

[test-dependencies]
kit = "../dev's kit"
```

`tea deps` prints one `name -> directory/src` line per local package.
It visits dependencies depth first in declaration order, listing each
parent before its children and each shared package only once. Add
`--test` to append the root project's test dependencies and their regular
dependencies. Each dependency exports only `src`. Its own include paths
and test dependencies stay private. The parent test process resolves
dependencies once and passes the result to its workers. See the
[three-package example](../../coffee/tea/examples/local/app/coffee.toml).

- Keys may contain ASCII letters, digits, underscores and
  hyphens. Each key must match the referenced package's `[package] name`.
  The root output name must be a single filename without apostrophes.
  The names `.` and `..` are invalid.
- Write each path as a nonempty double-quoted string or a
  [versioned inline table](#versions-and-offline-updates). Relative paths
  start in the directory containing the manifest that declares them.
  Absolute paths also work. Paths accept printable ASCII characters,
  including spaces, apostrophes and `#`, except for backslashes and embedded
  double quotes.
- Tea passes command-line `-I` paths first, followed by
  the root build includes, the root test includes for tests, and the
  resolved dependency directories. Ordinary imports still look beside
  the importing file first. Package names do not create module namespaces.
  The driver looks for `std.*` modules using its `std/src` layout.
- Tea rejects duplicate keys or dependency sections, multiple directories
  for one package name, cycles, dependency chains longer than 64 edges,
  and missing manifests or source directories. Each error gives exit status 1.
  Tea resolves local packages only and never downloads dependencies.

<a id="本地-c-静态库"></a>

### Local static C libraries

Add `greet = "../greet"` under `[dependencies.c_libraries]` in the project
manifest or in a local dependency's manifest. Put `greet.cfc` and either
`greet.o` or `libgreet.a` in that directory. A native library can declare
further dependencies in its own manifest. Tea passes a shared archive
after all its consumers and links each library once. Test-only dependencies
participate only in test builds. This feature requires the built-in static
linker. See [native dependencies](../../coffee/tea/NATIVE_DEPS.md) for
examples, lookup order and error handling.

<a id="版本与离线更新"></a>

## Versions and offline updates

To require a particular version, add a constraint alongside the local
path. In this example Tea reads `[package] version` from
`vendor/std/coffee.toml`. If several packages depend on the same local
package, its version must satisfy every requirement independently.

```toml
[dependencies]
std = { path = "vendor/std", version = "^0.1.0" }
```

A version has three decimal components, each from 0 to 2147483647.
Write zero as `0` and omit leading zeros. Tea does not support prerelease
tags, build metadata or compound constraints. A path alone requires no
version declaration.

| Requirement | Accepted versions |
|---|---|
| `1.2.3` or `=1.2.3` | Exactly 1.2.3 |
| `^1.2.3` | At least 1.2.3 and below 2.0.0 |
| `^0.2.3` | At least 0.2.3 and below 0.3.0 |
| `^0.0.3` | Exactly 0.0.3 |
| `~1.2.3` | At least 1.2.3 and below 1.3.0 |
| `>=1.2.3` | At least 1.2.3 |

### Transfer a source package

On both Linux and Windows, use `tea pack --to FILE` for a single package
or [`tea pack --deps --to FILE`](#rebuild-offline-with-dependencies) to
include local source dependencies. `tea unpack FILE --to DIR` detects
the format automatically. The destination's parent directory must exist.
Neither command overwrites an existing file or directory.

Windows rejects names in the same source directory that differ only in
ASCII letter case. During extraction, it also rejects archive paths that
would become identical after folding ASCII letters to lowercase.

In this Linux example, start at the repository root. Set `APP` to the
directory of an application that already declares `std`. Make sure
`target/` in the repository and `next/` in the application exist. The
archive path is absolute so it still works after changing directories.
The dependency path stays relative to the application.

```bash
archive="$PWD/target/std.cfp"
(cd library/std && tea pack --to "$archive")
cd "$APP"
tea unpack "$archive" --to next/std
tea update std --path next/std
tea check --locked
```

Without `--deps`, [`tea pack`](../../coffee/tea/src/cmd_pack.cf) writes
the deterministic `coffee-pack 1 sha256` format. It preserves one
`coffee.toml` and the `.cf` and `.cfc` files under `src/`. It excludes
`.git`, `target`, native objects and the `tests/` directory. The manifest limit
is 1 MiB and the archive body limit is 32 MiB. The source tree may contain
up to 16,384 entries and extend up to 64 levels below `src/`.

Tea rejects links, special files, paths that escape the package and
duplicate entries. On Linux, `unpack` verifies the entire body, stages the
tree in the destination's parent directory and publishes it in one rename.
SHA-256 detects corruption. Archives are unsigned, so verify their origin
separately. When moving a single package, keep any relative dependency
paths in its manifest valid.

<a id="连同依赖离线复建"></a>

### Rebuild offline with dependencies

Run this Bash example from the repository root with the toolchain
installed. Choose an unused archive path and a destination directory
that does not yet exist. The build needs no downloads.

```bash
archive="$PWD/cfquery.cfp"
(cd apps/cfquery && tea pack --deps --to "$archive")
tea unpack "$archive" --to restored
(cd restored && tea lock && tea build --locked -j 1)
```

If a build dependency is a portable library, [`pack --deps`](../../coffee/tea/src/pack_deps.cf)
writes `coffee-pack 3 sha256`. Tea packages each binary once under
`vendor/<key>/<module>.cflib`, preserves its static or shared binding and
generates a lock for the relocated tree. Unpack checks the index, bytes and
lock before writing the project. Run `tea build --locked` there. Shared
objects are built on the destination Linux host. The 32 MiB limit includes
the lock. [Tests](../../coffee/tea/tests/test_pack_cflib.cf) cover mixed
graphs, damaged inputs and conflicting exports.

Source-only bundles use `coffee-pack 2 sha256`. The root build entry and include paths must stay
within `src/`. Tea collects local source packages in the order it first
visits them in a depth-first traversal. It rewrites the archived manifests
so direct and transitive dependencies live under `vendor/<name>` at the
project root. Each shared package appears once and must satisfy every
incoming version constraint.

Tea rejects cycles, conflicting package identities and native dependencies.
A bundle may contain up to 1,024 packages and 16,384 dependency edges.
The body limit is 32 MiB. The archive contains normalized manifests and
sources for the build. It omits the original lock, test dependencies and
other assets. Run `tea lock` in the extracted project before using
`--locked`, as in the example.

<a id="switch-local-dependencies-with-tea-update-on-linux"></a>

### Switch local dependencies with tea update

For a [portable library](../../coffee/tea/README.md#update-a-portable-library-offline), use `tea update math --path next/scale.cflib --sha256 "$SCALE_SHA256"` on Linux or Windows. The optional pin must be 64 lowercase hexadecimal digits. Obtain it independently. Tea checks the same bytes it records in the lock and rejects duplicate exports and release hooks before publication. Retain the module filename for existing imports. The compiler validates function bodies when loading them.

[`tea update NAME --path DIR`](../../coffee/tea/src/cmd_update.cf) changes
only the path of the named entry in the root manifest. It preserves version
requirements, comments and line endings. The default section is
`[dependencies]`. Add `--test` to edit `[test-dependencies]`. Supply the
local directory yourself. Tea neither searches for candidate versions
nor contacts a server. Native libraries still use the separate
[C dependency table](../../coffee/tea/NATIVE_DEPS.md).

Tea validates the proposed dependency graph before replacing the manifest
and refreshing **the entire lock**. Review both diffs together. If the
lock replacement fails, Tea tries to restore the old manifest. Tea renames
the two files separately, so allow only one writer at a time. On Linux,
after a power failure or an interrupted update, run `tea lock --check` and
inspect any remaining `.tea-update-*` files before deciding whether to
restore the previous state or regenerate the lock.

On Windows, [Tea](../../coffee/tea/windows/update_publish.cf) checks the
original bytes through open handles before installing staged files. It
rejects malformed lock records, files held against replacement and linked
destinations. A missing lock can be created. If the existing lock has
invalid syntax, inspect it before explicitly regenerating it with `tea lock`.

## tea recover

**Windows only.** If `tea update` stops unexpectedly, leave all
`.tea-update-*` files in place. Run [`tea recover`](../../coffee/tea/windows/update_host.cf)
with no arguments in the original project directory under the original
Windows account. A pending or unsafe `.tea-update-pending` blocks `tea init`,
`tea update` and `tea lock`. The read-only `tea lock --check` remains
available. It cannot repair a partial update.

Before moving either destination, Tea publishes the journal as
`.tea-update-pending`. The [Windows adapter](../../coffee/tea/windows/update.c)
uses user-scoped DPAPI without prompting, with the volume serial number,
directory ID and journal file ID as additional input. Tea needs access to
the user's DPAPI keys. A copy of the journal has a different file ID, even
in the original directory. Copying the entire project also breaks recovery.
DPAPI protects only the journal. Other processes running as the same user
can also use those keys.
If Tea cannot protect the journal, publication stops before either
destination moves.

[Recovery](../../coffee/tea/windows/update_recover.cf) checks both
`coffee.toml` and `coffee.lock`, their staged files and `.old` backups
against the journal before changing anything. It verifies file identities,
sizes, SHA-256 digests and placement.

| State | Result |
|---|---|
| No journal | Exit 0. Leave untracked staging files and backups alone. |
| Both files match the intended result | Exit 0 after keeping the update and removing remaining backups. |
| Valid incomplete update | Exit 0 after restoring the previous state. If there was no lock, the project remains without one. |
| Unreadable or invalid journal, busy or linked files, unexpected edits or inconsistent state | Exit 1. Preserve the files for inspection. |

Tea removes the journal last. If rollback or cleanup fails, Tea returns 1.
Resolve any file access conflict and retry `tea recover`. Extra arguments,
including `--force`, return 2. After recovery, review both files and run
`tea lock --check` if a lock exists. The previous lock may already have
been stale.

Tea calls `FlushFileBuffers` on staged files and the journal. The manifest
and lock still move separately. Recovery covers process interruption.
Physical power loss can leave renames or file data missing or out of order,
so recovery is not guaranteed.

## tea lsp

Run `tea lsp [--test] [--locked] [-I DIR]... [--server PATH]` from the
project root. The editor exchanges JSON-RPC messages with the server
over standard input and output. At startup, Tea resolves the same search
paths it would use for a build. Add `--test` for test-only directories and `--locked`
to verify dependencies before launch. By default, Tea looks for `cflsp`
on `PATH` on Linux and `cflsp.exe` beside `tea.exe` on Windows.
Restart the server after editing the project manifest. See the
[language server guide](../../coffee/lsp/README.md) for supported features
and editor setup.

The Windows server accepts incremental edits and checks for cancellation
before and after analysis. It cannot interrupt analysis in progress.
Find references and rename for module-level symbols cover open documents only.

<a id="测试结果"></a>

## Test results

Tea reports one line per file with `ok`, `ok (cached)`, `FAILED (compile)`,
`FAILED (exit N)` or `FAILED (no result)`. For a failure, it shows up to
30 lines from the last 16 KiB of the relevant log. The summary counts files.

`tea test` returns 0 when all tests pass, 1 when a test fails or the
default directory contains no tests, and 2 for invalid command-line
arguments.

<a id="目录"></a>

## Test output directories

Each test gets its own `target/test/<stem>/` directory. The stem is the
filename without the directory or the `.cf` suffix.

| File | Contents |
|---|---|
| `bin` | Compiled test program. |
| `compile.log` | Compiler output. |
| `run.log` | Standard output and standard error from the program. |
| `status` | `compile` for a compilation failure, otherwise the program's exit status. |
| `result.cache` | Record of a successful run with `--cache`. Delete it to force the next run. |
| `result.cache.hit` | Marker for the parent's summary of cache hits in this run. It cannot establish success on its own. |

Tea discovers regular test files in bytewise filename order and keeps
explicit selections in the order given. The parent forks up to `-j`
workers directly. Each worker compiles with `--verify -j 1`.

The [runner](../../coffee/tea/src/test_runner.cf) starts `./bin` in the
test's directory. After 600 seconds it kills the test's process group,
reaps the direct child and reports 124 for that test. Descendants that
left the process group escape this timeout. The compilation step has
no such time limit.

`target/test/list` records the files selected for the current run. Tea
uses Linux `flock` to serialize invocations that share `target/test`.
Workers within each invocation can still run concurrently up to the
`-j` limit. The stem `list` is reserved. Tea rejects duplicate stems
in one invocation, so run files with the same stem separately.

## tea prof

```
tea prof [file.cf] [-I dir]... [-O0|-O1] [--jit] [--hz N] [--top N] [--seconds N] [--folded file] [--compiler path] [--prof path] [--cfjit path] [-- program arguments...]
```

Omit the file to use `[build] main`. Tea recompiles on each invocation
with `-g` and, by default, `-O1`. It normally returns the profiled
program's exit status. Supply a filename after `--folded` to save folded
stacks and put program arguments after `--`.

- **Native mode** adds `--static` and writes the line table to
  `target/prof/<stem>.lines`.
- **JIT mode** uses `cfjit --lines` to produce the `.cflib.lines` file.
  The profiler creates a fresh `target/prof/jit-<pid>.map` for each
  run. It stops if the path already exists and removes the map it
  created after sampling.

Tea checks `--hz`, `--top` and `--seconds` against the
[`cfprof` limits](cfprof.md) before compiling. When the `--seconds N`
limit expires, the profiler terminates the program, prints the report
and returns 124.

## tea jit

```
tea jit [file.cf] [-I dir]... [--compiler path] [--jit path] [--target name] [--runner cmd] [--no-run] [-- program arguments...]
```

Omit the file to use `[build] main`. Tea writes the module to
`target/jit/<stem>.cflib`. Use `--no-run` to stop after preparing the
module. Pass program arguments after `--`.

`--emit-lib=runtime` bypasses the native link manifest. Tea uses the adjacent
`.cflib.inputs` file to check the working directory, the full compiler
command (including the entry, ordered search paths and target), the
compiler contents, the entry file and the CFL2 contents. It also checks
the paths and contents of `.cf` and `.cfc` files under the entry directory,
search directories, `library/std/src` and the selected compiler's SDK library.

Edits that preserve timestamps, new files that shadow existing ones
and deletions all trigger a rebuild. Even an unused file can cause a
rebuild. A failed scan disables reuse. Use only one writer per output
directory.

By default Tea runs `cfjit` from `PATH`. `--jit path` selects another
executable. On Linux you can run an AArch64 or RV64 build under QEMU.

```bash
qemu-aarch64 ./cfjit.aarch64 --print-target
tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64
tea jit --runner qemu-riscv64 --jit ./cfjit.riscv64
```

With `--runner cmd`, Tea reads the guest file at the given path before
compiling. It recognizes little-endian 64-bit Linux ELF executables for
x86-64, AArch64 and RV64. The inferred target enters the build record,
so switching guests invalidates a library built for another CPU.
`--no-run` reads the header without launching the runner or JIT.

Supply `--target name` to override inference, for example when using a
wrapper. Without an explicit target, an unreadable or unrecognized guest
fails with exit code 2 before compilation. The JIT checks that a target
passed to it matches its running architecture. See `tea jit --help`.

`cfjit --cache` stores a `.cim` image beside the module. The
[CIM4 key](../../coffee/jit/README.md) covers the tool, module contents,
verification setting, target and execution mode. Tea returns the program's
exit status or 1 on a front-end failure.

<a id="相关"></a>

## See also

[How to run the tests](../how-to/run-the-tests.md)
