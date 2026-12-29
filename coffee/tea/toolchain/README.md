# Tea toolchain

Tea installs complete SDKs side by side. The manager and launchers are native
Coffee executables. No Python installation or C compiler is needed to use them.

## Inspect a managed SDK

With a manager built from this branch, run `tea toolchain inspect --json`.
It resolves the same version as `which`, verifies the installed files against
the local receipt and lists recognized relative paths in `artifacts`. Schema 1
covers the six tools, the manager, JIT libraries, C headers, Python and Rust
binding entry points, JS modules and their TypeScript declarations when present.
The inventory includes `TARGET` and `VERSION` where available. Before running
the first tool during installation, Tea checks each supplied label against
the host and selected version. Older SDKs without these files still go
through archive verification and the normal executable checks.
The command neither launches the tools nor loads their libraries. Check the
runtime ABI and optional exports separately before use.
The manager home must be trusted and writable for the installation lock.

## First installation

From the 0.13.1 SDK, run `tea toolchain setup stable`.
If Tea is not installed yet, run the verified `tea-toolchain` executable
directly. The published v0.13.0 SDK predates the manager.

After setup, the launcher in `~/.coffee/bin` handles `tea toolchain` itself.
It forwards project commands such as `tea build` to the selected SDK.
Check `tea toolchain which tea` and `tea help build` if a build option
is missing. Installing `stable` selects a released SDK on first setup,
even when the manager came from a development build.

```sh
./tea-toolchain setup stable
export PATH="$HOME/.coffee/bin:$PATH"
tea toolchain doctor
coffee2 --version
```

On Windows x64, use PowerShell.

```powershell
.\tea-toolchain.exe setup stable
$env:Path = "$HOME\.coffee\bin;$env:Path"
tea toolchain doctor
```

Set `TEA_TOOLCHAIN_HOME` to an absolute private directory before setup
to replace `~/.coffee`. Put its `bin` first on PATH. Setup does not edit
shell profiles or the registry. Each of the six launcher names receives a
copy of the manager. Tea locates the selected SDK relative to the launcher's
home and forwards arguments without a shell. The launchers can select older
SDKs and handle `tea toolchain` even when the selected Tea predates it.
Run setup from an external copy when replacing launchers on Windows.
Keep the manager home and SDK store writable only by trusted users.

### Linux RISC-V profiles

The baseline RV64 manager keeps `~/.coffee` and selects
`coffee-v<VERSION>-linux-riscv64.tar.gz`. Its existing directories and receipts
stay valid. The manager packaged for RVA23 selects
`coffee-v<VERSION>-linux-riscv64-rva23.tar.gz` and expects
`riscv64-linux-rva23` in `TARGET` when present. Its default home is
`~/.coffee-rva23`, with launchers in `bin` and SDKs under
`toolchains/<VERSION>-linux-riscv64-rva23`. Use the manager from the desired
archive for setup. If overriding `TEA_TOOLCHAIN_HOME`, use separate homes and
stores for the two profiles so they keep independent launchers and defaults.

The Linux packaging script passes `--features=tea.rva23` only when building
the RVA23 manager. Both targets report `riscv64` as their architecture.
The manager selects the package without executing a CPU probe.

### Download transport

Downloads use WinHTTP on Windows and system libcurl on macOS and Linux.
On Linux the static manager carries a Coffee HTTPS client in the same
executable. For online installation it extracts that client from
`/proc/self/exe` into a private staging directory in the SDK store and
runs it directly. The store must allow execution. The client needs glibc
2.34 or later, `libcurl.so.4` with HTTPS support and trusted CA certificates.
No curl command is invoked. Offline installation with `--archive` keeps
the network client inactive and needs none of its shared libraries.
Coffee's standard library handles SHA-256, ZIP, gzip and tar data.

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

## User configuration and storage

Run `tea toolchain config` to find the management home, active SDK
directory, previous directory (if any), default version and effective
offline policy. Use `--json` for scripts. An installation looks like this
before moving the SDKs.

```text
~/.coffee/                         # or TEA_TOOLCHAIN_HOME at setup
  bin/                             # stable commands on PATH
  lib/proxies.json                 # hashes of managed launchers
  config.toml                      # SDK storage and download policy
  settings                         # current and previous default versions
  .lock                            # OS lock for updates
  toolchains/
    0.13.0-<host>/                 # SDK, standard library and native tools
      .tea-toolchain.json          # archive digest and installed file hashes
```

Each launcher belongs to the home used at setup. To keep commands on
PATH and put the SDKs on a larger drive, pick a new **absolute path**
under your control. The destination must not exist or overlap the active
SDK directory. Close tools writing to the installation first.

```sh
tea toolchain relocate "$HOME/Coffee SDKs"
tea toolchain doctor
tea toolchain config --json
```

On Windows, for example, run `tea toolchain relocate "D:\Coffee SDKs"`.
Tea copies every installed SDK, checks its files and runs the copied
compiler and Tea before switching the configuration atomically. Unexpected
files, links and damaged SDKs stop the move. The old directory stays in
place. Budget enough free space for both copies. Future installs, updates
and uninstalls affect only the active directory.

`tea toolchain relocate --rollback` verifies the previous directory and
switches back, retaining both copies. If you changed defaults after the
move, select a version available in both locations first. Later changes
to either directory stay local to that copy. Only the last directory
pair is tracked. Use `tea toolchain rollback` to change the default
**version** within the active directory.

For a new installation, you can create `config.toml` in the management
home before setup. Use an absolute path and forward slashes, including
on Windows. For existing installations use `relocate` so Tea copies and
checks the SDKs. Editing a directory value by hand only changes lookup.

```toml
directory = "D:/Coffee SDKs"
offline = true
```

`tea toolchain config --offline on` persists the offline policy.
Use `--offline off` to allow downloads. For a single process,
`TEA_TOOLCHAIN_OFFLINE=1` or `0` overrides that setting. In offline mode
use an exact version and `--archive` for installation. Project pins have
no control over directories or downloads.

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

The SDK packaging scripts build `main.cf` for each target. The Python
integration harness tests a packaged native manager in a temporary home.
It does not fetch releases or modify the user's installation.

```sh
python3 -B coffee/tea/toolchain/tests/installed.py /path/to/SDK.tar.gz
```

On Linux, run `python3 -B coffee/tea/toolchain/tests/online_linux.py /path/to/tea-toolchain`
to check the embedded client and reject a damaged trailer. Pass `--online`
to test a pinned public SDK download and the response size cap with an empty PATH.

Pass `--previous ARCHIVE` to exercise switching and rollback, or
`--manager PATH` to use an external native manager with an older SDK.
