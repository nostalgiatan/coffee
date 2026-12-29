"""Tea SDK selection and installation. Requires Python 3.11 or later."""
import argparse
from contextlib import contextmanager
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
import zipfile

if sys.version_info < (3, 11):
    raise SystemExit("tea toolchain requires Python 3.11 or later")

import tomllib

if __package__ is None:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import bundle
from tea_sdk import Error, acquire, digest, host, small_file, unpack, version


TOOLS = ("coffee2", "tea", "cflsp", "cfjit", "cfld", "cfprof")
PIN = "coffee-toolchain.toml"
RECEIPT = ".tea-toolchain.json"
MANAGER = "tea-toolchain.pyz"
EXE = ".exe" if os.name == "nt" else ""


def home_path():
    path = Path(os.environ.get("TEA_TOOLCHAIN_HOME", "~/.coffee")).expanduser()
    if not path.is_absolute() or path == path.parent or os.pathsep in str(path):
        raise Error("TEA_TOOLCHAIN_HOME must be an absolute user directory suitable for PATH")
    return path.resolve()


def installed(home, number):
    return home / "toolchains" / f"{version(number)}-{host()}"


def tools(root):
    return root if os.name == "nt" else root / "bin"


def executable(root, tool):
    if tool not in TOOLS:
        raise Error(f"unsupported tool {tool!r}; expected one of {', '.join(TOOLS)}")
    path = tools(root) / (tool + EXE)
    if not path.is_file() or not os.access(path, os.X_OK):
        raise Error(f"this SDK does not provide {path.name}")
    return path


def environment(root):
    env = os.environ.copy()
    env["PATH"] = str(tools(root)) + os.pathsep + (env.get("PATH") or os.defpath)
    env["CFJIT_LIB_DIR"] = str(root if os.name == "nt" else root / "lib")
    env["CFJIT_BIN"] = str(tools(root) / ("cfjit" + EXE))
    return env


@contextmanager
def modifying(home):
    """Serialize writers with a lock released by the OS even after a crash."""
    home.mkdir(mode=0o700, parents=True, exist_ok=True)
    with (home / ".lock").open("a+b") as lock:
        try:
            if os.name == "nt":
                import msvcrt
                lock.seek(0)
                msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as exc:
            raise Error("another Tea toolchain operation is in progress") from exc
        yield


def read_json(path):
    data = json.loads(path.read_bytes())
    if not isinstance(data, dict):
        raise Error(f"invalid state in {path}")
    return data


def write_atomic(path, text):
    with TemporaryDirectory(dir=path.parent) as tmp:
        staged = Path(tmp) / "state"
        staged.write_bytes(text.encode("utf-8"))
        staged.replace(path)


def save(path, data):
    write_atomic(path, json.dumps(data, sort_keys=True) + "\n")


def save_defaults(home, current, previous=None):
    # Both launcher implementations read the first line without starting Python.
    write_atomic(home / "settings", f"{version(current)}\n{version(previous) if previous else ''}\n")


def state(home):
    path = home / "settings"
    if not path.exists():
        return {}
    with path.open("rb") as handle:
        lines = small_file(handle, 160).decode("ascii").splitlines()
    if len(lines) != 2:
        raise Error("invalid default SDK state")
    return {"default": version(lines[0]), "previous": version(lines[1]) if lines[1] else None}


def select(home, explicit=None):
    if explicit is not None:
        return version(explicit), "command line"
    if os.environ.get("TEA_TOOLCHAIN"):
        return version(os.environ["TEA_TOOLCHAIN"]), "TEA_TOOLCHAIN"
    cwd = Path.cwd()
    for parent in (cwd, *cwd.parents):
        pin = parent / PIN
        if pin.exists():
            if not pin.is_file():
                raise Error(f"expected a toolchain file at {pin}")
            with pin.open("rb") as handle:
                data = tomllib.loads(small_file(handle, 65536).decode("utf-8-sig"))
            spec = data.get("toolchain")
            if not isinstance(spec, dict) or set(spec) != {"channel"}:
                raise Error(f"expected [toolchain] with only channel in {pin}")
            return version(spec["channel"]), str(pin)
    current = state(home).get("default")
    if not current:
        raise Error("no default SDK; run tea toolchain install stable")
    return version(current), "default"


def receipt(root, number):
    path = root / RECEIPT
    if not path.is_file() or root.is_symlink():
        raise Error(f"SDK {number} is not installed; run tea toolchain install {number}")
    info = read_json(path)
    if (info.get("version") != number or info.get("host") != host()
            or not isinstance(info.get("files"), dict)):
        raise Error(f"invalid SDK receipt at {path}")
    digest(info.get("sha256"))
    return info


def verify(root, info, *, strict=False):
    # Walk the actual installed tree. Never treat keys in the receipt as paths.
    expected = dict(info["files"])
    def fail(exc):
        raise exc

    for parent, dirs, names in os.walk(root, onerror=fail):
        for name in dirs + names:
            item = Path(parent) / name
            if item.is_symlink():
                raise Error(f"unexpected link {item}")
        for name in names:
            item = Path(parent) / name
            key = item.relative_to(root).as_posix()
            if key == RECEIPT:
                continue
            if key not in expected and not strict:
                continue
            if not item.is_file() or key not in expected:
                raise Error(f"unexpected SDK file {item}")
            with item.open("rb") as handle:
                if hashlib.file_digest(handle, "sha256").hexdigest() != expected.pop(key):
                    raise Error(f"modified SDK file {item}")
    if expected:
        raise Error(f"missing SDK file {next(iter(expected))}")


def smoke(root, number):
    if not (root / "library/std/src/std.cf").is_file():
        raise Error("SDK does not contain the Coffee standard library")
    for tool in ("coffee2", "tea"):
        result = subprocess.run([executable(root, tool), "--version"], cwd=root,
                                env=environment(root), capture_output=True, timeout=25)
        if result.returncode or result.stdout.strip() != f"{tool} {number}".encode():
            raise Error(f"{tool} --version did not report {number}")


def activate(home, number):
    root = installed(home, number)
    verify(root, receipt(root, number))
    smoke(root, number)
    old = state(home).get("default")
    if old != number:
        save_defaults(home, number, old)


def install(home, args):
    target = host()
    kits = home / "toolchains"
    kits.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=home) as tmp:
        stage = Path(tmp)
        number, archive, sha = acquire(args.channel, target, stage, args.archive, args.sha256)
        root = installed(home, number)
        if root.exists():
            info = receipt(root, number)
            if info["sha256"] != sha:
                raise Error("a different SDK is already installed under this version")
            verify(root, info)
            smoke(root, number)
        else:
            staged = stage / "sdk"
            files = unpack(archive, staged, f"coffee-v{number}-{target}")
            smoke(staged, number)
            save(staged / RECEIPT, dict(version=number, host=target, sha256=sha, files=files))
            staged.rename(root)
        if args.action == "setup":
            setup(home, root, stage)
        if args.action == "update" or not state(home).get("default"):
            activate(home, number)
        print(f"Installed Coffee {number} for {target} in {root}")
        if args.action == "setup":
            print(f"Add this directory first on PATH: {home / 'bin'}")


def uninstall(home, number):
    current = state(home)
    if current.get("default") == number:
        raise Error("select another default SDK before uninstalling this version")
    root = installed(home, number)
    verify(root, receipt(root, number), strict=True)
    with TemporaryDirectory(dir=home) as tmp:
        root.rename(Path(tmp) / "removed")
        if current.get("previous") == number:
            save_defaults(home, current["default"])
    print(f"Removed Coffee {number}")


def unix_proxy(home, target, python, name):
    # Keep common unpinned invocations out of the Python interpreter.
    command = shlex.join([python, "-I", "-B", "-X", "utf8", str(target), "--proxy", name])
    return f'''#!/bin/sh
home={shlex.quote(str(home))}
tool={name}
manager() {{ exec {command} "$@"; }}
if [ -n "$TEA_TOOLCHAIN" ]; then manager "$@"; fi
if [ "$tool" = tea ] && [ "${{1-}}" = toolchain ]; then manager "$@"; fi
case "${{1-}}" in +*) manager "$@" ;; esac
dir=$(pwd -P) || manager "$@"
while :; do
    pin="${{dir%/}}/coffee-toolchain.toml"
    if [ -e "$pin" ] || [ -L "$pin" ] || [ ! -x "$dir" ]; then manager "$@"; fi
    if [ "$dir" = / ]; then break; fi
    dir=${{dir%/*}}
    dir=${{dir:-/}}
done
IFS= read -r version < "$home/settings" || manager "$@"
case "$version" in ''|*[!a-zA-Z0-9._-]*) manager "$@" ;; esac
kit="$home/toolchains/$version-{host()}"
if [ ! -f "$kit/{RECEIPT}" ] || [ ! -x "$kit/bin/$tool" ]; then manager "$@"; fi
export PATH="$kit/bin:$PATH" CFJIT_LIB_DIR="$kit/lib" CFJIT_BIN="$kit/bin/cfjit"
exec "$kit/bin/$tool" "$@"
'''


def setup(home, root, stage):
    """Install proxies without editing user profiles, PATH or the registry."""
    manager = stage / MANAGER
    bundle.build(manager)
    target = home / "lib" / MANAGER
    launchers = {target: manager}
    python = str(Path(sys.executable).absolute())
    if os.name == "nt":
        with zipfile.ZipFile(manager) as archive:
            template = archive.read("proxy.cf").decode("utf-8")
        values = {"@PYTHON@": Path(python).as_posix(), "@MANAGER@": target.as_posix(),
                  "@HOME@": home.as_posix()}
        source = re.sub("@PYTHON@|@MANAGER@|@HOME@", lambda m: values[m[0]], template)
        (stage / "proxy.cf").write_text(source, encoding="utf-8")
        subprocess.run([executable(root, "coffee2"), "proxy.cf", "-I",
                        root / "library/std/src/platform/windows", "--no-cc", "--verify",
                        "-j", "1", "-o", "proxy.exe"], check=True, cwd=stage,
                       env=environment(root), timeout=120)
    for name in TOOLS:
        path = stage / (name + EXE)
        if os.name == "nt":
            shutil.copyfile(stage / "proxy.exe", path)
        else:
            path.write_text(unix_proxy(home, target, python, name), encoding="utf-8")
            path.chmod(0o755)
        launchers[home / "bin" / path.name] = path
    owners = home / "lib" / "proxies.json"
    old = read_json(owners) if owners.exists() else {}
    new = {}
    changes = []
    for dest, src in launchers.items():
        dest.parent.mkdir(exist_ok=True)
        new[dest.name] = hashlib.sha256(src.read_bytes()).hexdigest()
        if dest.is_symlink():
            raise Error(f"refusing to replace a link: {dest}")
        if dest.exists():
            existing = hashlib.sha256(dest.read_bytes()).hexdigest()
            if existing != old.get(dest.name):
                raise Error(f"refusing to overwrite an unmanaged file: {dest}")
            if existing == new[dest.name]:
                continue
        changes.append((dest, src))
    replaced = []
    try:
        for dest, src in changes:
            backup = stage / ("previous-" + dest.name) if dest.exists() else None
            if backup:
                shutil.copy2(dest, backup)
            src.replace(dest)
            replaced.append((dest, backup))
        save(owners, new)
    except OSError:
        for dest, backup in reversed(replaced):
            if backup:
                backup.replace(dest)
            else:
                dest.unlink()
        raise


def run(home, tool, words, explicit=None):
    number, _ = select(home, explicit)
    root = installed(home, number)
    receipt(root, number)
    command = [str(executable(root, tool)), *words]
    if os.name == "nt":
        return subprocess.run(command, env=environment(root)).returncode
    os.execve(command[0], command, environment(root))


def cli(home, argv):
    parser = argparse.ArgumentParser(prog="tea toolchain", description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    for action, help_text in [("setup", "Install an SDK and user-local launchers"),
                              ("install", "Install a verified release"),
                              ("update", "Install and select the latest stable release")]:
        cmd = actions.add_parser(action, help=help_text)
        if action == "update":
            cmd.set_defaults(channel="stable", archive=None)
        else:
            cmd.add_argument("channel", nargs="?", default="stable", help="exact version or stable")
            cmd.add_argument("--archive", type=Path, help="offline SDK archive (exact version required)")
        cmd.add_argument("--sha256", help="expected archive SHA-256")
    for action, description in [("default", "Select an installed SDK"),
                                ("uninstall", "Remove an inactive SDK")]:
        actions.add_parser(action, help=description).add_argument("version")
    actions.add_parser("rollback", help="Restore the previous default")
    actions.add_parser("list", help="List native SDKs")
    actions.add_parser("which", help="Find the selected executable").add_argument("tool", choices=TOOLS)
    for action, description in [("show", "Show the active SDK"), ("doctor", "Check installed SDK files and versions")]:
        actions.add_parser(action, help=description).add_argument("--json", action="store_true")
    cmd = actions.add_parser("run", help="Run an SDK tool at an exact version")
    cmd.add_argument("version")
    cmd.add_argument("tool", choices=TOOLS)
    cmd.add_argument("words", nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    if args.action == "run":
        return run(home, args.tool, args.words, args.version)
    if args.action == "list":
        suffix = "-" + host()
        for kit in sorted((home / "toolchains").glob("*" + suffix)):
            if (kit / RECEIPT).is_file():
                print(kit.name.removesuffix(suffix))
    elif args.action in ("show", "doctor", "which"):
        number, source = select(home)
        root = installed(home, number)
        info = receipt(root, number)
        if args.action == "which":
            print(executable(root, args.tool))
        else:
            if args.action == "doctor":
                verify(root, info)
                smoke(root, number)
            available = [name for name in TOOLS if (tools(root) / (name + EXE)).is_file()]
            report = dict(version=number, host=host(), source=source, root=str(root),
                          bin=str(tools(root)), tools=available, sha256=info["sha256"])
            if args.json:
                print(json.dumps(report))
            else:
                for key, value in report.items():
                    print(f"{key}: {value}")
    else:
        with modifying(home):
            if args.action in ("setup", "install", "update"):
                install(home, args)
            elif args.action == "uninstall":
                uninstall(home, version(args.version))
            else:
                number = args.version if args.action == "default" else state(home).get("previous")
                if not number:
                    raise Error("no previous default to restore")
                activate(home, version(number))
                print(f"Default SDK: {version(number)}")
    return 0


def main(argv):
    if len(argv) >= 2 and argv[0] == "--proxy":
        manager = Path(sys.argv[0]).resolve()
        if manager.name != MANAGER or manager.parent.name != "lib":
            raise Error("proxy dispatch requires an installed manager")
        home = manager.parent.parent
        os.environ["TEA_TOOLCHAIN_HOME"] = str(home)
        tool = Path(argv[1]).name
        if os.name == "nt":
            tool = tool.lower().removesuffix(".exe")
        words = argv[2:]
        if tool == "tea" and words[:1] == ["toolchain"]:
            return cli(home, words[1:])
        explicit = words.pop(0)[1:] if words and words[0].startswith("+") else None
        return run(home, tool, words, explicit)
    return cli(home_path(), argv)


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except (Error, OSError, ValueError, subprocess.SubprocessError, tarfile.TarError,
            zipfile.BadZipFile, http.client.HTTPException) as exc:
        print(f"tea toolchain: {exc}", file=sys.stderr)
        sys.exit(1)
