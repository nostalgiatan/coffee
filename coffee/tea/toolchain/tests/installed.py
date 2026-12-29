"""Exercise a real SDK without writing to the user's home or changing PATH globally."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).resolve().parents[1]
EXE = ".exe" if os.name == "nt" else ""


def check(archive, previous=None):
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
        launch = [sys.executable, "-I", "-B", "-X", "utf8"]

        def run(*words, status=0, expected=None, scope=env):
            result = subprocess.run(words, cwd=work, env=scope, timeout=150,
                                    capture_output=True, encoding="utf-8", errors="replace")
            stdout = result.stdout.strip()
            if result.returncode != status or (expected is not None and stdout != expected):
                raise AssertionError(f"{words}: {result.returncode} {stdout} {result.stderr}")
            return stdout

        pyz = root / "tea-toolchain.pyz"
        run(*launch, SOURCE / "bundle.py", pyz)
        current = number(archive)
        run(*launch, pyz, "setup", current, "--archive", archive)
        tea = home / "bin" / ("tea" + EXE)
        cc = home / "bin" / ("coffee2" + EXE)
        cmd = (tea, "toolchain")
        run(*cmd, "list", expected=current)
        report = json.loads(run(*cmd, "doctor", "--json"))
        if report["sha256"] != hashlib.sha256(archive.read_bytes()).hexdigest():
            raise AssertionError("wrong SDK digest")
        if report["version"] != current or report["source"] != "default":
            raise AssertionError(report)
        run(*cmd, "which", "coffee2", expected=str(Path(report["bin"]) / cc.name))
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
        # The normal path must not start the interpreter. A missing manager
        # should not stop a previously configured default compiler.
        manager = home / "lib" / "tea-toolchain.pyz"
        hidden = manager.with_suffix(".disabled")
        manager.rename(hidden)
        saved = home / "original"
        old.rename(saved)
        try:
            run(cc, "--version", expected=f"coffee2 {current}")
            run(tea, "--version", expected=f"tea {current}")
        finally:
            saved.rename(old)
            hidden.rename(manager)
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
        run(*cmd, "install", current, "--archive", archive, "--sha256", "0" * 64, status=1)
        run(*cmd, "uninstall", current, status=1)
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
        run(*cmd, "which", "coffee2", expected=str(Path(report["bin"]) / cc.name))
        run(cc, "--version", expected=f"coffee2 {current}")
        print(f"PASS Tea toolchain setup, pinning, dispatch and integrity for {report['host']}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--previous", type=Path)
    args = parser.parse_args()
    check(args.archive.resolve(strict=True),
          args.previous.resolve(strict=True) if args.previous else None)
