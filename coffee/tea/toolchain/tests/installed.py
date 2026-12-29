"""Exercise a real SDK without writing to the user's home or changing PATH globally."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile
import zipfile

from negative import check_invalid_inputs

EXE = ".exe" if os.name == "nt" else ""


def packaged_manager(archive, root):
    """Read only the native manager from the local CI package."""
    fields = archive.with_name(archive.name + ".sha256").read_text("ascii").split()
    if (len(fields) != 2 or fields[1].removeprefix("*") != archive.name
            or hashlib.sha256(archive.read_bytes()).hexdigest() != fields[0].lower()):
        raise AssertionError("archive checksum mismatch")
    manager = root / ("tea-toolchain" + EXE)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as package:
            content = package.read(archive.stem + "/" + manager.name)
    else:
        name = archive.name.removesuffix(".tar.gz") + "/bin/" + manager.name
        with tarfile.open(archive, "r:gz") as package:
            member = package.getmember(name)
            if not member.isfile():
                raise AssertionError("expected a regular manager executable")
            with package.extractfile(member) as source:
                content = source.read()
    manager.write_bytes(content)
    manager.chmod(0o700)
    return manager


def check(archive, previous=None, manager=None):
    def number(path):
        match = re.match(r"coffee-v(.+)-(linux|macos|windows)-", path.name)
        if not match:
            raise ValueError(f"expected an official release archive name, got {path.name}")
        return match[1]

    with tempfile.TemporaryDirectory(prefix="Tea SDK 雪 ") as temp:
        root = Path(temp).resolve()
        home = root / "local kit"
        project = root / "project & files"
        work = project / "nested"
        work.mkdir(parents=True)
        pin = project / "coffee-toolchain.toml"
        env = dict(os.environ, TEA_TOOLCHAIN_HOME=str(home), TEA_TOOLCHAIN_OFFLINE="1")
        env.pop("TEA_TOOLCHAIN", None)
        env.pop("CFJIT_BIN", None)
        env.pop("CFJIT_LIB_DIR", None)

        def run(*words, status=0, expected=None, scope=env, error=None):
            result = subprocess.run(words, cwd=work, env=scope, timeout=150,
                                    capture_output=True, encoding="utf-8", errors="replace")
            stdout = result.stdout.strip()
            if (result.returncode != status or (expected is not None and stdout != expected)
                    or (error is not None and error not in result.stderr)):
                raise AssertionError(f"{words}: {result.returncode} {stdout} {result.stderr}")
            return stdout

        if manager is None:
            manager = packaged_manager(archive, root)
        current = number(archive)
        run(manager, "setup", current, "--archive", archive)
        tea = home / "bin" / ("tea" + EXE)
        cc = home / "bin" / ("coffee2" + EXE)
        cmd = (tea, "toolchain")
        run(*cmd, "list", expected=current)
        if os.name == "posix":
            import fcntl
            lock = home / ".lock"
            with lock.open("r+b") as held:
                fcntl.flock(held, fcntl.LOCK_EX)
                run(*cmd, "config", "--offline", "on", status=1, error="lock")
            saved_lock = home / "saved.lock"
            lock.rename(saved_lock)
            try:
                lock.symlink_to(saved_lock)
                run(*cmd, "config", "--offline", "on", status=1, error="lock")
            finally:
                lock.unlink(missing_ok=True)
                saved_lock.rename(lock)
            store = home / "toolchains"
            linked = root / "linked"
            linked.symlink_to(store, target_is_directory=True)
            run(*cmd, "relocate", linked / "nested", status=1)
            if (store / "nested").exists():
                raise AssertionError("relocation followed a directory link")
        report = json.loads(run(*cmd, "doctor", "--json"))
        if report["sha256"] != hashlib.sha256(archive.read_bytes()).hexdigest():
            raise AssertionError("wrong SDK digest")
        if report["version"] != current or report["source"] != "default":
            raise AssertionError(report)
        inventory = json.loads(run(*cmd, "inspect", "--json"))
        kit = Path(report["root"])
        stem = archive.name.removesuffix(".tar.gz").removesuffix(".zip")
        host = stem.removeprefix(f"coffee-v{current}-")
        if report["host"] != host or kit.name != f"{current}-{host}":
            raise AssertionError(report)
        if host in ("linux-riscv64", "linux-riscv64-rva23"):
            other = "linux-riscv64" if host.endswith("-rva23") else "linux-riscv64-rva23"
            run(*cmd, "install", current, "--archive", root / f"coffee-v{current}-{other}.tar.gz",
                status=1, error="expected the native archive")
            defaults = dict(env, HOME=str(root))
            defaults.pop("TEA_TOOLCHAIN_HOME")
            config = json.loads(run(manager, "config", "--json", scope=defaults))
            expected_home = root / (".coffee-rva23" if host.endswith("-rva23") else ".coffee")
            if Path(config["home"]) != expected_home:
                raise AssertionError(config)
        files = inventory["artifacts"]
        for label in ("TARGET", "VERSION"):
            if (label in files) != (kit / label).is_file():
                raise AssertionError(inventory)
        client = "bindings/python/cfjit_client.py"
        if (client in files) != (kit / client).is_file():
            raise AssertionError(inventory)
        # Older archives and CLI-only targets have no JS entry points.
        js = {p.relative_to(kit).as_posix() for p in (kit / "bindings/js").glob("*")
              if p.name.endswith((".mjs", ".d.ts", ".d.mts"))}
        if js != {f for f in files if f.startswith("bindings/js/")}:
            raise AssertionError(inventory)
        if (inventory["schema"] != 1 or any(inventory[k] != report[k] for k in
                ("version", "root", "host", "source", "sha256")) or len(files) != len(set(files))
                or not all((kit / f).is_file() for f in files)
                or not {cc.name, tea.name} <= {Path(f).name for f in files}):
            raise AssertionError(inventory)
        run(*cmd, "inspect", status=1)
        compiler = Path(report["bin"]) / cc.name
        if Path(run(*cmd, "which", "coffee2")) != compiler:
            raise AssertionError("which did not resolve the selected compiler")
        run(*cmd, "run", current, "tea", "--version", expected=f"tea {current}")
        run(tea, "--version", expected=f"tea {current}")
        run(cc, "--version", expected=f"coffee2 {current}")
        old = home / "toolchains"
        moved = root / "移动 & SDK"
        run(*cmd, "config", "--offline", "on")
        run(*cmd, "relocate", moved)
        settings = json.loads(run(*cmd, "config", "--json"))
        if (Path(settings["directory"]) != moved or Path(settings["previous_directory"]) != old
                or not settings["offline"] or not Path(report["root"]).is_dir()):
            raise AssertionError(settings)
        if not Path(run(*cmd, "which", "coffee2")).is_relative_to(moved):
            raise AssertionError("which still uses the old SDK directory")
        # A relocated SDK must work even when the original volume is absent.
        saved = home / "original"
        old.rename(saved)
        try:
            run(cc, "--version", expected=f"coffee2 {current}")
            run(tea, "--version", expected=f"tea {current}")
        finally:
            saved.rename(old)
        (work / "price & count.cf").write_text("def main() -> int:\n    return 42\n", encoding="utf-8")
        binary = "check result" + EXE
        mode = "--static" if sys.platform.startswith("linux") else "--no-cc"
        run(cc, "price & count.cf", mode, "-o", binary)
        run(work / binary, status=42)

        # Forward metacharacters directly, with no shell interpolation.
        run(tea, "toolchain", "run", current, "coffee2", "price & count.cf",
            mode, "-o", "second & result" + EXE)
        run(work / ("second & result" + EXE), status=42)
        pin.write_text('[toolchain]\nchannel="999.999.999"\n')
        run(cc, "--version", status=1)
        run(cc, "+" + current, "--version", expected=f"coffee2 {current}")
        run(cc, "--version", expected=f"coffee2 {current}", scope=dict(env, TEA_TOOLCHAIN=current))
        pin.write_text(f'[toolchain]\nchannel="{current}"\n')
        if not json.loads(run(*cmd, "show", "--json"))["source"].endswith(pin.name):
            raise AssertionError("project pin not selected")
        pin.unlink()
        run(*cmd, "install", current, "--archive", archive, "--sha256", "0" * 64,
            status=1, error="SHA-256 mismatch")
        run(*cmd, "uninstall", current, status=1)
        check_invalid_inputs(run, cmd, root, archive, current, pin, moved)
        if previous:
            other = number(previous)
            run(*cmd, "install", other, "--archive", previous)
            run(*cmd, "default", other)
            run(cc, "--version", expected=f"coffee2 {other}")
            pin.write_text(f'[toolchain]\nchannel="{current}"\n')
            run(cc, "--version", expected=f"coffee2 {current}")
            run(cc, "--version", expected=f"coffee2 {other}", scope=dict(env, TEA_TOOLCHAIN=other))
            pin.unlink()
            run(cc, "+" + current, "--version", expected=f"coffee2 {current}")
            run(*cmd, "rollback")
            run(*cmd, "uninstall", other)
        run(*cmd, "list", expected=current)
        run(cc, "--version", expected=f"coffee2 {current}")
        run(*cmd, "relocate", "--rollback")
        if Path(run(*cmd, "which", "coffee2")) != compiler:
            raise AssertionError("directory rollback did not restore the compiler")
        run(cc, "--version", expected=f"coffee2 {current}")
        print(f"PASS Tea toolchain setup, pinning, dispatch and integrity for {report['host']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--manager", type=Path, help="native tea-toolchain executable for older SDK archives")
    args = parser.parse_args()
    check(args.archive.resolve(strict=True),
          args.previous.resolve(strict=True) if args.previous else None,
          args.manager.resolve(strict=True) if args.manager else None)
