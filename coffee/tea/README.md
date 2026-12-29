# coffee/tea

Run `tea --help` for the command list or `tea help check` for help with
source checks. To locate the compiler and standard library, run `tea doctor`.

Tea 0.13.1 adds [SDK management](toolchain/README.md) and native library
builds.
Check `tea help build` for `--native-lib` in the selected SDK.

From a package root, `tea fmt --check` scans `src/` and `tests/` on Linux,
macOS and Windows. For machine-readable output, use `tea check --json` for
source diagnostics and `tea test --json` for individual test results. See the [Tea reference](../../docs/reference/tea.md#check-an-installation)
and [VS Code commands](../../editors/vscode/README.md).

Use `tea build --native-lib` to produce a host DLL, shared object or dylib
from a project with C ABI exports. The [libtea example](lib/README.md)
uses `[features]` to select exports at compile time. In `coffee/tea/lib`,
run `tea build --native-lib --no-default-features --features frontend`
to embed the lexer, parser and syntax diagnostics in a host application.

On Linux, Windows and macOS, `tea build --lib` uses `coffee2 --emit-lib` to write a portable
`.cflib` library with scalar values, length views, fixed arrays or transferred strings and nested classes.
[Use a local `.cflib` dependency](../../docs/reference/tea.md#portable-libraries)
to build and check a client without the library's source. On Linux x86-64, AArch64 or RV64
you can also [publish a shared library](#build-a-linux-shared-library) or
[link a portable library at startup](#shared-portable-libraries).

[Select features and target dependencies](../../docs/reference/tea.md#select-dependencies-and-features)
once for builds, tests, locks and the language server. Use `tea check --features fast`
for a root feature and `tea deps --target=aarch64-windows` to inspect that graph.

The [Windows x86-64 preview](../platform/windows/README.md) supports `init`,
`toolchain`, `doctor`, `deps`, `fmt`, `lock`, `update`, `recover`, `check`, `build`, `run`, `test`, `lsp`,
`pack` and `unpack`. Keep `coffee2.exe` and
`cflsp.exe` beside `tea.exe`. Builds use a single process and the built-in PE
linker. `lock --check` and `--locked` on check, build, run, test and lsp verify
the same local Coffee sources and test dependencies as on Linux. Preserve
both platform trees and line endings when moving a locked package.
The [Wine lock checks](windows/tests/check-lock.sh) compare both writers.
Both systems can create and extract single packages and `--deps` bundles
using the [same codec](src/cmd_pack.cf). The [archive tests](windows/tests/check-pack.sh)
compare the resulting bytes and exercise invalid paths and existing destinations.
Choose a new destination and keep package paths portable across both filesystems.

On Linux and Windows, `tea update NAME --path PATH [--test]` accepts a local
package directory or a [portable library file](#update-a-portable-library-offline).
Both hosts validate the complete dependency graph before switching paths.
Allow one writer.
[Windows publication](windows/update_publish.cf) flushes staged changes and
a DPAPI-protected journal before replacing the manifest and lock separately.
If the process stops, run [`tea recover`](../../docs/reference/tea.md#tea-recover)
under the original Windows account in the original project directory.
[Recovery](windows/update_recover.cf) keeps a verified complete update or
rolls back a verified partial one. It leaves untracked files alone.
Check an existing lock with `tea lock --check` afterwards. Recovery after
physical power loss is not guaranteed.

### Portable module names

On Linux, Windows and macOS, each declared `.cflib` needs a valid module
identifier as its filename stem. One dependency key owns each case-sensitive
module name in the selected graph. For example, if `math` selects
`vendor/scale.cflib`, a second key cannot select `other/scale.cflib` or
another path to the same file. Tea reports both keys and paths.

Transitive dependencies can repeat `math` with the same file and binding.
Tea passes one input and records its first depth-first path and SHA-256
digest once. `tea deps` checks ordinary dependencies. `tea deps --test`
and `tea lock` also check test dependencies. A matching lock from an older
Tea cannot override a module conflict. Locking still hashes the file bytes
without parsing the CFL2 index.

Run the [module regression](tests/test_cflib_modules.cf) on Linux with
`tea test -j 1 tests/test_cflib_modules.cf` from this directory.

### Static portable libraries on Windows and macOS

Use a module identifier such as `scale` for the provider package name.
Run `tea build --lib -j 1` on a self-contained entry with a `c def` export.
Copy `target/build/scale.cflib` to the client's `vendor/` directory and add
`math = "vendor/scale.cflib"` under `[dependencies]`. Import the export with
`from scale import twice of c` if its name is `twice`. An explicit
`link = "static"` works too. Both hosts reject `link = "shared"`.

Run `tea lock`, then `tea run --locked -j 1`. Builds and tests pass the
file to the built-in linker. The executable can run without the library.
The compiler reads declarations directly from each binary for `tea check`.
Object-only checks leave imports unresolved and need no temporary sidecar.

Run the [host regression](tests/check-host-cflib.sh) with matching tools
in one directory. Use `bash check-host-cflib.sh ./tea work` in the linked
macOS Tea directory or `bash tests/check-host-cflib.sh SDK/tea.exe work`
from this directory on a Linux host with Wine.

The remaining commands and the test instructions below target Linux.

[tea](src/main.cf) reads the current project's configuration and invokes
`coffee2`, `cflsp`, `cfjit` and `cfprof`. [Bootstrap](../driver/README.md#bootstrap-on-linux)
builds all five tools. From the repository root, put them on `PATH` before
changing directories. Some tests invoke the tools by name.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$PWD/target/tea-work"
export TMPDIR="$PWD/target/tea-work" TMP="$PWD/target/tea-work" TEMP="$PWD/target/tea-work" PATH="$W:$PATH"
(cd coffee/tea && tea build --whole --debug && PATH="$PWD/target/debug:$PATH" target/debug/tea test --compiler "$W/coffee2" -j 1)
(cd coffee/lexer && tea run --debug --whole)
```

## Manage compiler versions

[Tea toolchain](toolchain/README.md) installs SDKs side by side. Run
`tea toolchain doctor` inside your project to check version selection.

## Start a project offline

Run these commands in an empty Linux directory with `tea` and `coffee2` on
`PATH`. The generated example uses Coffee's built-in runtime.

```sh
tea init hello
tea lock
tea fmt --check src/main.cf tests/test_main.cf
tea check --locked
tea test --locked -j 1
tea run --locked -j 1
```

Check in `coffee.lock` alongside the manifest. After an intentional dependency
change, run `tea lock` and review the diff. [Lock scope and examples](../../docs/reference/tea.md#tea-lock)
cover the root manifest, transitive local packages, test dependencies and
selected native inputs. Keep those files locally available. Paths and hashes
cannot restore missing content.

## Projects and commands

[Project loading](src/project.cf) reads `coffee.toml`. The entry is `[build] main`
(default `src/main.cf`) and the output name is `[package] name` (default `a.out`).
Use `[build] include` for module directories shared by builds and tests, and
`[test] include` for extra test paths. These lists are passed as `-I` arguments.

| Command | What it runs |
| --- | --- |
| [`tea doctor`](src/cmd_doctor.cf) | Locate tools and the standard library. |
| [`tea init [NAME]`](src/cmd_init.cf) | Create a manifest, program and test in this directory without overwriting existing files. |
| [`tea lock [--check]`](src/cmd_lock.cf) | Write a deterministic SHA-256 inventory or verify it read-only. Pass `--locked` to build, run, test, check or lsp. |
| [`tea pack --to FILE` and `tea unpack FILE --to DIR`](src/cmd_pack.cf) | Transfer a single source package offline. Add [`--deps`](src/pack_deps.cf) to include transitive local sources and portable libraries. SHA-256 covers the entire archive body. Both commands require a new destination. |
| [`tea deploy`](#publish-or-check-a-shared-linux-application) | Publish and verify a Linux application with its shared libraries. Use [`--pack` and `--unpack`](#transfer-a-deployment-as-one-file) for offline transfer. |
| [`tea update NAME --path PATH [--test] [--sha256 HEX]`](src/cmd_update.cf) | Check the proposed graph, edit one path and refresh the entire lock. A file update can require a specific SHA-256 digest. |
| [`tea lsp [--test] [--locked]`](../lsp/README.md) | Start cflsp with this project's import search order. |
| [`tea fmt [--check] [PATH...]`](src/cmd_fmt.cf) | Format files or list differences. Pass files or directories. Re-lex before replacing each file. |
| [`tea check [--json]`](src/cmd_build.cf) | Compile the project entry with IR verification and discard the object. No link or project outputs. |
| [`tea std install --from DIR --to DIR/std`](../../docs/reference/tea-std-install.md) | Copy an offline standard library snapshot to a new package directory and print the dependency entry. |
| [`tea deps [--test]`](src/deps.cf) | List local package sources in search order and [native libraries](NATIVE_DEPS.md) in static link order. |
| [`tea build`](src/cmd_build.cf) | Use `-j N` with `build` or `run` to set the compiler worker count. Incremental compilation to `target/build/<name>` with objects in `target/obj`. `--whole` compiles the whole program together. `--debug` selects `target/debug`, `-g` and, unless overridden, `-O0`. |
| [`tea build --session`](src/cmd_session.cf) | Linux host only. Start a foreground compiler with a fixed project and a single worker. The controller owns stdin and stdout. |
| `tea run` | Builds and runs the entry. Use `--` before program arguments. |
| [`tea jit`](src/cmd_jit.cf) | Writes a runtime library under `target/jit` and runs `cfjit --cache`. Use `--no-run` to stop after producing the library. |
| [`tea prof`](src/cmd_prof.cf) | Builds with debug information under `target/prof` and runs `cfprof`. `--jit` profiles generated code using a fresh map under `target/prof`. `--seconds N` bounds the sampling time. |
| [`tea test`](src/cmd_test.cf) | Compiles and runs individual test programs. |

`tea jit` and `tea prof` also accept an explicit `file.cf`. For `src/foo.cf`,
`tea jit` uses `coffee2 --emit-lib=runtime` to produce `target/jit/foo.cflib`.
`tea prof --jit` uses the same option with `-g` and asks `cfjit` to write
`target/prof/foo.cflib.lines` beside `target/prof/foo.cflib`. The CFL2 header
identifies the library as portable or runtime. See the
[command reference](../../docs/reference/tea.md) for tool overrides and options.

Run `tea jit --help` for the Linux runner options. With an AArch64 build of
`cfjit`, use `tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64`. Tea
reads the executable header before looking up the cached library, including
under `--no-run`. For a wrapper, supply `--target aarch64-linux` explicitly.

## Machine-readable test results

`tea test --json -j 1` prints one JSON object per selected test file on
Linux, macOS and Windows. All three accept `--cache`. Linux also supports `-j 2`. The
[reference](../../docs/reference/tea.md#machine-readable-tests) describes
the status values and log limits. The command keeps its exit status so
CI can fail on compile errors as well as failed test programs.

## Linux build sessions

Run `tea build --session` with a session-capable `coffee2` on PATH or
select it with `--compiler /path/to/coffee2`. Tea resolves the project,
includes, features and optional `--locked` check once. Restart the session
when these inputs or the compiler options change. Use one writer per
project output.

Tea starts `coffee2 --session <entry>` with the selected includes and
optimization level, then `--incremental target/obj-session --function-units
-j 1 --verify -o target/build/<name>`. Enabled features add a hash suffix
to the cache directory. Whole builds, debug builds, library outputs,
shared dependencies, explicit targets and larger worker counts are excluded.

The child inherits stdin and stdout directly. Wait for ASCII `R`, send
one `B` and read one `0` (success) or `1` (build failed) before sending
another request. Each message is a single byte without a newline. Read
diagnostics on stderr. Send `Q` or close stdin to end the session. Tea
waits and returns the worker exit status. A compiler without session
support may print usage text on stdout. Only `R` confirms startup.

## Build a Linux shared library

Use a full native Linux compiler on x86-64, AArch64 or RV64. For a package
named `scale`, export a self-contained function from the project entry.

```coffee
c def twice(x: int) -> int:
    return x * 2
```

```sh
tea lock
tea build --lib --shared --locked -j 1
```

Tea keeps `target/build/scale.cflib` and uses it for both the declarations
in `scale.cfc` and the host code in `libscale.so` in the same directory.
Copy just the latter two files to the client's `vendor/` directory. A client
can now compile without the provider's source or portable library.

```coffee
from scale import twice of c

def main() -> int:
    return twice(21)
```

```sh
coffee2 client.cf -I "$PWD/vendor" --no-cc --verify -j 1 -o client
./client  # exits with 42
```

Pass the **directory** to `-I`. The executable looks there for `libscale.so`
at startup. For a relocatable application built by Tea, use the
[`link = "shared"` dependency](#shared-portable-libraries) below instead.

Use a valid module identifier for the package name. Avoid `c`, `m`, `libc`
and `libm`, which are reserved here. Source dependencies are allowed.
The portable export rules of `coffee2 --emit-lib` apply. File-valued
`.cflib` and `.cfc` inputs, `--debug` and foreign targets are rejected.
Omit `--target` or specify the native CPU with an optional `-linux` suffix.
Plain `tea build --lib` only builds the portable file.

Tea checks the lock before compiling with `--locked`. It stages all three
outputs, checks the ELF and exported names, and refuses links or special
files at the destinations. Each file is renamed separately. Tea rolls
back earlier renames on a publication error. Let the command finish before
copying the set. An interruption can leave a mix of versions.

Run [the provider regression](tests/test_lib_shared.cf) from this directory
with `tea test -j 1 tests/test_lib_shared.cf`. It removes the provider sources
and portable file before compiling the client, then checks startup with and
without the shared object.

## Shared portable libraries

Use the full native Linux compiler on x86-64, AArch64 or RV64. The file stem determines
the module in `from scale import scale of c`. The dependency key can differ.

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "shared" }
```

Run `tea lock`, then `tea run --locked -j 1`. The manifest digest pins the
link mode and the `cflib` entry pins the input bytes. An omitted `link` or
`link = "static"` keeps static binding. A graph can mix the two modes across
libraries. Conflicting modes for one dependency fail resolution.

[Tea's shared build](src/shared_link.cf) snapshots the portable inputs.
It uses `coffee2 --emit-obj` on the client with those files as declarations,
`--shared` on shared inputs and `--emit-obj` on static inputs. The Coffee ELF
linker checks export ownership and writes a `$ORIGIN` runpath. Use
[`tea deploy`](#publish-or-check-a-shared-linux-application) to put the
executable and the required `lib<module>-<sha256>.so` files together.
The digest in a filename identifies generated bytes. The loader does not
verify it. Older versions may remain after a rebuild.

Shared builds use a whole client object. The dynamic linker emits no DWARF
even when `--debug` selects `target/debug` and `-O0`. Declare native objects
and archives explicitly with `[dependencies.c_libraries]` or file-valued
`-I` inputs. The shared link does not search include directories for native
implementations. For deterministic tests with shared inputs, use
[`tea test --locked --cache`](#cache-a-shared-test-on-linux). `check` and
`lsp` use declarations only. `build --lib`, `jit`, `prof` and other targets
reject shared inputs.
Run the [deployment regression](tests/test_shared_cflib.cf)
with the rebuilt Tea first on `PATH` in this directory.

```sh
tea test -j 1 tests/test_shared_cflib.cf tests/test_cflib.cf
```

### Publish or check a shared Linux application

Use [`tea deploy`](src/cmd_deploy.cf) to publish a build for a compatible
Linux host. Replace `client` with the package name and choose a new directory
under an existing parent.

```sh
tea build --locked -j 1
tea deploy target/build/client --to ../release --with-manifest
tea deploy --verify ../release
../release/client
```

Move the entire directory and preserve file permissions, or
[transfer one archive](#transfer-a-deployment-as-one-file). On the other host,
run `tea deploy --verify DIR` again before starting the program. Verification
needs only Tea. The program itself runs without Coffee tools, sources or
portable inputs. The host supplies the matching glibc loader, libc and any
required system math library.

Tea reads `DT_NEEDED` and `RUNPATH` from the executable's ELF program
headers. It requires `$ORIGIN` and at least one Coffee shared library.
By default, Tea looks beside the executable for each provider. It checks
the SHA-256 in each name and the native ELF tables. Deployment never runs the
client, invokes a compiler or reads a project manifest.

The [ELF reader](src/cmd_deploy.cf) checks the program headers, dynamic
strings and [provider tables](src/shared_link.cf) directly in the same
bytes used for hashing and publication. It avoids a second buffer of
one 64-bit integer per input byte. For a 4 MiB binary this saves a
32 MiB allocation. Tea still keeps the checked files in memory, and
packing and unpacking also need space for the archive.

- `--to DIR` publishes the executable and just the providers it needs.
  Statically linked code stays in the program. Older libraries, portable
  inputs, system libraries and unrelated files stay behind.
- `--with-manifest` adds `coffee.deploy` to that same publication. This
  filename is reserved in this mode. The file records the executable and
  provider names and digests in the format used by `--write-manifest`.
- `tea deploy --verify DIR` finds the sole executable by its mode, rebuilds
  the inventory and compares it with `DIR/coffee.deploy`. It rejects missing,
  changed or extra files, subdirectories, symlinks and special mode bits.
  The program needs owner execute permission. Keep execute bits clear on
  the libraries and manifest.
- `tea deploy EXE --check` lists verified providers without requiring a
  bundled manifest. Use it on a build tree that also contains other files.

Both checks are read-only. Publication stages the verified bytes in a private
directory and uses one no-replace rename. An existing destination is never
replaced. The rename gives atomic visibility without guaranteeing durability
after power loss.

#### Pin a release for offline deployment

`tea build --locked` checks build inputs against `coffee.lock`. To catch a
different executable that still passes the ELF and library checks, record
the outputs of a trusted build before copying them. Keep the deployment
manifest separately and use a fresh filename for each release.

```sh
tea deploy target/build/client --write-manifest client-v1.manifest
tea deploy target/build/client --to ../release-v1 --with-manifest --manifest client-v1.manifest
tea deploy --verify ../release-v1 --manifest client-v1.manifest
```

`--write-manifest` creates a new file under an existing directory and
refuses to replace anything. The first line is `coffee-deploy 1 sha256`.
Each following line contains a lowercase SHA-256 digest, a space, the kind
(`executable` first, then `shared`), a space and the file's basename.
All lines end in LF. Libraries follow the executable's `DT_NEEDED` order.
Moving the directory preserves the manifest. Renaming the executable
changes it.

`--manifest FILE` compares the entire file with a fresh inventory of the
verified bytes. Tea never opens paths from the manifest. A mismatch stops
`--to` before staging. On success Tea publishes the same bytes it checked.
The external file is never copied. With `--with-manifest`, Tea generates
`coffee.deploy` from the verified bytes. With `--verify DIR --manifest FILE`,
both manifests must match. The bundled copy alone detects accidental changes.
Keep a trusted copy separately to detect replacement of the whole directory.

#### Assemble a release from a local provider directory

Several releases can share one offline directory of content-named libraries.
Keep the original `lib<module>-<sha256>.so` filenames. Bring the executable
with its original basename and the trusted manifest created at build time.

```sh
tea deploy incoming/client --check --providers store --manifest client-v1.manifest
tea deploy incoming/client --to installed --with-manifest --providers store --manifest client-v1.manifest
tea deploy --verify installed --manifest client-v1.manifest
./installed/client
```

`--providers DIR` requires a trailing `--manifest FILE`. Tea reads each exact
Coffee `DT_NEEDED` name directly from that directory. Other versions in the
directory are ignored. A missing file, symlink, digest mismatch or wrong ELF machine
fails the operation even when a good copy exists beside the executable.
The check verifies the inputs for assembly. The executable still uses
`$ORIGIN` at runtime, so run the published copy. The installed directory
is self-contained for Coffee providers and can be packed as usual.

#### Transfer a deployment as one file

Start with a directory published using `--with-manifest`. The original
project and build tree can be gone. On the sending Linux host, run

```sh
tea deploy --pack ../release-v1 --to client-v1.cfd --manifest client-v1.manifest
```

Copy the archive to a compatible Linux host. Obtain the trusted manifest
independently. In a directory containing just those two files, run

```sh
tea deploy --unpack client-v1.cfd --to installed --manifest client-v1.manifest
tea deploy --verify installed --manifest client-v1.manifest
./installed/client
```

Both `--pack` and `--unpack` accept a trailing `--manifest FILE`. Use it on both
hosts to bind the transfer to a particular release. Without it, Tea checks
internal consistency only. Anyone replacing the entire archive could also
replace the bundled manifest and recompute the checksum.

Packing verifies the whole directory exactly as `--verify` does and writes
the checked bytes in dependency order. Choose a new archive outside that
directory. Restoring checks the archive SHA-256, parses the native client
again, derives every provider name from `DT_NEEDED`, verifies each library
and reconstructs `coffee.deploy` for bytewise comparison. Tea requires no
compiler or external archiver. It never runs the client during either step.

Use existing parent directories and fresh destinations. Tea reads back
staged bytes before a single no-replace rename. It restores execute permission
only on the client (requested modes `0755` for the client and `0644` for the
other files, subject to umask) and checks the resulting roles before
publication. Ownership, exact modes and timestamps do not travel.

The `.cfd` suffix is conventional. Version 1 starts with
`coffee-deploy-pack 1 sha256` and the client basename, each followed by LF.
The name is a printable ASCII leaf of up to 255 bytes without slashes or
backslashes. Payloads follow for the client, its Coffee providers in order
and the bundled manifest. Each has a canonical decimal byte count, LF and
exactly that many raw bytes. The final 64 lowercase hex digits cover all
preceding bytes. Tea allows up to 512 KiB of framing and manifest space
above the 32 MiB binary budget. Source archives use separate commands and
formats (`tea pack` and `tea unpack`).

#### Limits and tests

Use native Tea Linux builds with up to 32 MiB of executable and providers
combined. Paths must be free of symlinks. Providers with their own
`DT_NEEDED` entries and clients with other dependencies beyond Coffee
providers, `libc.so.6` and `libm.so.6` are unsupported. Trust the executable
separately. The check covers its recorded Coffee dependencies, leaving
system libraries, loader environment overrides and subsequent file changes
outside its scope.

Run the [offline deployment test](tests/test_deploy.cf) with
`tea test -j 1 tests/test_deploy.cf`. It rebuilds a mixed static and shared
project, runs two releases side by side and checks the relocated directory
against both manifests. It also exercises deterministic archive round trips,
lost execute permissions, unexpected entries, damaged archives with fresh
checksums, substitution of a consistent release and failed publication.

Two cases change the high 32 bits of a provider's program or section
header table offset and update the digest in the client. Both `--check`
and `--to` must reject these files even with a matching SHA-256.

The test also assembles two releases from one provider directory, runs both
after moving that directory away and compares the first archive byte for
byte with the original. It rejects a foreign ELF machine even when the
provider digest, client and release manifest agree.

## Rebuild with portable dependencies offline

Run these commands in a project with a direct or transitive `.cflib`
dependency. Use the rebuilt Tea and a compatible local `coffee2`.

```sh
tea pack --deps --to ../app.cfp
tea unpack ../app.cfp --to ../restored
(cd ../restored && tea lock --check && tea build --debug --locked -j 1)
```

Tea writes `coffee-pack 3 sha256` when the ordinary dependency graph
contains a portable library. Each library appears once under
`vendor/<dependency-key>/<module>.cflib`. The filename preserves the import
name even when the key differs. Rewritten manifests record `link = "static"`
for the default and explicit static cases, or `link = "shared"`. The build
creates any required shared objects on the destination Linux host.

If the original project has a `coffee.lock`, its ordinary dependency records
must match the inputs being packed. Test-only records stay local. Tea leaves
the project untouched and creates a lock for the relocated manifests, dependency
sources and binary bytes. Unpack recomputes this lock before publication.
Both operations check the CFL2 index and checksum, reject conflicting paths
or link modes, and reject duplicate module names or exported symbols.
The compiler checks function bodies during the build.

The 32 MiB archive body limit includes the lock. Bundles exclude tests,
native objects and generated shared libraries. Target and feature tables
remain unsupported. Source-only bundles retain v2 and need `tea lock` after
unpacking. Single-package archives retain v1.

### Update a portable library offline

Suppose the client imports `from scale import scale of c` and declares
`math = { path = "vendor/math/scale.cflib", link = "static" }` under
`[dependencies]`. Copy the new file to `incoming/scale.cflib` alongside
the old release. Keep the filename so the import still works. Use the
dependency key `math` to select the manifest entry.

On Linux or Windows, set `SCALE_SHA256` to the provider's independently
verified digest of the new file, written as 64 lowercase hexadecimal digits.
The following commands use a Bash shell and a new archive destination.

```sh
tea update math --path incoming/scale.cflib --sha256 "$SCALE_SHA256"
tea lock --check
tea run --locked -j 1
tea pack --deps --to ../updated.cfp
```

The [update command](src/cmd_update.cf) checks the proposed build and test
dependencies, including transitive libraries. It checks each CFL2 index
and checksum and rejects duplicate modules or conflicting function, class
and cleanup hook names. The optional `--sha256` compares the selected file's
digest with the same bytes Tea pins in the lock. It applies only to a
`.cflib` path. Omit it to accept any release that passes the graph checks.
Add `--test` to select a root entry in `[test-dependencies]`.

A validation failure leaves both project files untouched. On success Tea
edits only the selected path, preserves the link mode and refreshes the
**entire** lock. Review other changed pins too. Tea leaves the library
files in place. Build the client to check API compatibility and function
bodies. A digest alone cannot identify the publisher.

For an in-place Linux shared provider update, pass the existing path after
replacing the file. If several packages declare the same key, each edge must
still resolve to the same file and link mode. The lock records the path from
the first visit, which can include parent directories from a nested package.
Tea checks the pin against that entry even if the root spells the path
differently. A stale lock blocks a locked test before cache lookup.

Run the [transfer](tests/test_pack_cflib.cf) and
[update](tests/test_update_cflib.cf) regressions on Linux from this
directory with the rebuilt Tea first on `PATH`.

```sh
tea test -j 1 tests/test_pack_cflib.cf tests/test_update_cflib.cf
```

## Tests

```text
tea test [--locked] [--json] [--cache] [-I dir]... [--compiler path] [-j N] [file.cf]...
```

With no filenames, tea selects `tests/*.cf`. To rerun one test, pass its
project-relative path, for example `tea test -j 1 tests/test_tokens.cf` in
`coffee/lexer`. Tea uses `coffee2 --verify` and runs up to four tests concurrently
by default. Tea enumerates files in byte order and forks workers directly.

Use `--cache` for deterministic tests whose inputs are covered by the
[cache checks](../../docs/reference/tea.md). An `ok (cached)` result skips
both compilation and execution. Each worker resolves the test directory,
Tea and the compiler together from the project directory. The [Linux scanner](src/cache_scan.cf) uses directory descriptors, statx and /proc/self/fd. The [serial scanner](windows/serial_cache.cf) on Windows and macOS uses Tea's checked file and directory operations. An incomplete scan forces a fresh run.
Changing a tool's resolved path invalidates the result even if its bytes
are unchanged. Tests that depend on external data, environment variables
or side effects should use the default full run.

The [Linux runner](src/test_runner.cf) gives each compiled test 600 seconds.
On timeout it kills the test's process group and reports 124. Compilation has
no such deadline. Tests run in `target/test/<stem>/` with
`bin`, `compile.log`, `run.log` and
`status`. Check those logs for the full failure output. `target/test/list` records
the selection. Exit status is 0 for success, 1 for failed or missing tests and
2 for invalid arguments.

### Cache a shared test on Linux

Use both flags to reuse a successful test that links shared `.cflib` files.
For example, if the root test dependency `math` points to the same provider
as a nested package, run these commands from the client after replacing it.

```sh
tea update math --path "../vendor dir/scale.cflib" --test --sha256 "$SCALE_SHA256"
tea lock --check
tea test --locked --cache -j 1 tests/value.cf
tea test --locked --cache -j 1 tests/value.cf
```

The first run after a provider change rebuilds the client. The second can
report `ok (cached)`. The [worker](src/test_cache.cf) checks the exact lock
accepted by the parent and scans both shared and static inputs. It reads
`DT_NEEDED` from the test executable and verifies each required Coffee
library against its content-based filename using the
[deployment checks](src/cmd_deploy.cf). A missing or damaged provider forces
a rebuild. Unused older releases beside the executable do not affect reuse.
Tea rechecks the inputs and deployment after execution before saving a result.

Shared tests run without reuse if the lock is unchecked, an `LD_*` variable
is present, or Tea cannot verify the deployment. This includes tests that
use no shared Coffee export and deployments over the 32 MiB verification
limit. The cache assumes a stable system loader and system libraries.
Run the [mixed dependency regression](tests/test_shared_cache.cf) with
`tea test -j 1 tests/test_shared_cache.cf` and the rebuilt Tea first on
`PATH`, with loader overrides unset.

## Local projects

Use a directory containing `coffee.toml` and `src/` for each dependency.
For example, the following application uses a sibling package for settings
and a separate library for its tests.

```toml
[package]
name = "app"

[dependencies]
settings = "../settings"

[test-dependencies]
fixtures = "../test helpers"
```

A versioned dependency uses a one-line table, for example
`std = { path = "vendor/std", version = "^0.1.0" }`. Every incoming edge checks
the selected package. See the [version and archive reference](../../docs/reference/tea.md#版本与离线更新)
for exact, caret, tilde and minimum versions, size limits and lock recovery.
Single-package archives exclude transitive packages, native objects, tests and other assets.
A checksum detects corruption. Verify package provenance separately.

Each key must match the referenced project's `[package] name`. Use ASCII
letters, digits, underscores and hyphens for keys. Write each path as a single
nonempty double-quoted string on one line. Paths support printable ASCII,
including spaces, apostrophes and `#`, without backslashes or embedded double
quotes. A comment may follow the closing quote. Relative paths start at the
manifest that declares them. Absolute local paths also work.

- `tea deps` prints one `name -> directory/src` per resolved package. Add
  `--test` to include the root's test dependencies. An empty list prints
  nothing. These commands do not invoke the compiler.
- `build`, `run`, `jit`, `prof` and `test` use the same resolver. Tea visits
  packages depth first in declaration order, listing each before its children.
  Tests append the root's test dependencies and their regular dependencies.
  A library's own test dependencies and include lists stay private.
- The compiler receives command-line `-I` directories first, then root build
  includes, root test includes for tests, then the resolved directories.
  Ordinary imports still check beside the importing file first. Import the
  module's name, for example `from settings import load_settings` for
  `src/settings.cf`. Package keys do not introduce namespaces. Use distinct
  module names to avoid shadowing. For `std.*`, point `std` at the repository's
  `library/std` package to preserve the compiler's `std/src` layout.
- Shared directories reached by multiple paths or symlinks appear once.
  A repeated key in one section, conflicting directories for one package
  name, a cycle, a missing manifest or source directory, or a dependency
  deeper than 64 edges fails resolution with exit status 1. Tea never fetches
  packages or selects versions. The project reader supports a TOML subset.
- JIT verifies the command, working directory, compiler, source and library
  contents using `target/jit/<stem>.cflib.inputs`. A missing or unversioned
  record forces a rebuild. Tea scans source trees
  conservatively, including the default standard library. A failed scan
  disables reuse. See the [JIT reference](../../docs/reference/tea.md#tea-jit).

### Run the example

The [app](examples/local/app/coffee.toml) imports the local
[settings library](examples/local/settings/src/settings.cf), which declares
the in-tree standard library. Run these commands from `coffee/tea` with
the rebuilt Tea and the matching compiler on `PATH`.

```sh
export PATH="$PWD/target/debug:$PATH"
cd examples/local/app
tea deps
tea run --debug -j 1
tea test -j 1
tea jit
```

The app prints `coffee:4096` using the last port in [app.conf](examples/local/app/app.conf).
The [integration test](tests/test_deps.cf) also constructs a diamond graph,
checks test isolation, switches a transitive dependency and exercises errors.
