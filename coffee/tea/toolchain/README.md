# Tea toolchain

Install complete Coffee SDKs side by side. Each SDK keeps its compiler,
standard library, tools and available host bindings together. Management
and project selection use Python 3.11+ with the standard library. An
unpinned default tool starts without Python.

## First installation

From this checkout, on Linux or macOS:

```sh
python3 -I -B coffee/tea/toolchain/toolchain.py setup 0.13.0
export PATH="$HOME/.coffee/bin:$PATH"
tea toolchain doctor
coffee2 --version
```

In Windows x64 PowerShell:

```powershell
python -I -B coffee/tea/toolchain/toolchain.py setup 0.13.0
$env:Path = "$HOME\.coffee\bin;$env:Path"
tea toolchain doctor
coffee2 --version
```

If the SDK includes `tea-toolchain.pyz` beside Tea, use
`tea toolchain setup 0.13.0` instead of the Python command. Original
0.13.0 packages need the checkout or a trusted copy of this zip application
for bootstrap. After setup, the launcher handles `tea toolchain` even for
older Tea binaries.

Set `TEA_TOOLCHAIN_HOME` to an absolute private directory before setup
to replace `~/.coffee`. Put its `bin` first on PATH. The examples update
only the current shell. Setup never edits profiles or the Windows registry.
It creates six launchers and installs the manager under `lib`. On Windows
the verified SDK builds a native launcher with `coffee2 --no-cc`. Unix
uses shell launchers. If the Python executable moves, repeat setup from
the checkout. Keep the SDK paths and launcher files under your control.

## Releases and offline installation

```sh
tea toolchain install stable
tea toolchain install 0.13.0-dev2
tea toolchain list
tea toolchain default 0.13.0
tea toolchain show --json
tea toolchain which coffee2
tea toolchain run 0.13.0-dev2 coffee2 --version
coffee2 +0.13.0 --version
```

The first installation sets a default. Additional installs leave it in
place. `tea toolchain update` installs the latest stable release and
selects it. `tea toolchain rollback` restores the previous default. Stop
tools using an old SDK before running `tea toolchain uninstall VERSION`.
It refuses to remove the default, modified files or unexpected files.

Online installation checks the GitHub release metadata and the matching
`.sha256` before extracting. To avoid the GitHub API quota, use an exact
version and a trusted archive SHA-256. The manager downloads the official
checksum and archive over HTTPS and verifies both against the supplied
digest. For example, for the **Windows x64** 0.13.0 release only:

```powershell
tea toolchain install 0.13.0 --sha256 2947334618345dad6d1e79e108a170e0c35b45118fdd248fd7ff176696a05756
```

For offline use, keep the original archive filename and matching checksum
file together. Alternatively supply a trusted `--sha256` with the archive.
Checksums detect changes but do not authenticate an untrusted publisher.
Installation executes the verified compiler and Tea to check their versions.

```sh
export TEA_TOOLCHAIN_OFFLINE=1
tea toolchain install 0.13.0 --archive ./coffee-v0.13.0-linux-x86_64.tar.gz
```

Only native release packages are selected. Linux RISC-V uses the baseline
RV64 archive. A compiler target and the machine running the SDK can differ.
Older packages can lack specific tools or bindings. Use `show` to see the
actual tools and `doctor` to verify file digests and compiler versions.

## Per-project selection

Save `coffee-toolchain.toml` at the project root:

```toml
[toolchain]
channel = "0.13.0"
```

The launcher selects an explicit `+VERSION` or `run VERSION` first, then
`TEA_TOOLCHAIN`, then the nearest pin in the current directory or its
parents, then the user default. Pins require an exact installed version.
Missing pins never trigger a download or silently select another SDK.
Direct paths into `toolchains/` bypass the launchers. For an editor,
use `tea toolchain which cflsp` in the workspace to find the selected
language server.

## Packaging and tests

```sh
python3 -B coffee/tea/toolchain/bundle.py tea-toolchain.pyz
python3 -B -m unittest discover -s coffee/tea/toolchain/tests -v
python3 -B coffee/tea/toolchain/tests/installed.py /path/to/coffee-v0.13.0-linux-x86_64.tar.gz
```

Pass `--previous ARCHIVE` to the integration test to exercise two versions
and rollback. It uses a temporary home and does not fetch releases.
