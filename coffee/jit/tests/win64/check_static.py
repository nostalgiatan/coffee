"""Verify a packaged MinGW archive or a native /MT build on x64 Windows."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
JIT = HERE.parents[1]


def gcc():
    for name in ("x86_64-w64-mingw32-gcc", "gcc", "C:/mingw64/bin/gcc.exe",
                 "C:/msys64/mingw64/bin/gcc.exe", "C:/msys64/ucrt64/bin/gcc.exe",
                 "C:/ProgramData/chocolatey/lib/mingw/tools/install/mingw64/bin/gcc.exe"):
        compiler = shutil.which(name)
        if compiler and subprocess.check_output([compiler, "-dumpmachine"]).strip() == b"x86_64-w64-mingw32":
            return compiler
    raise RuntimeError("x64 MinGW gcc required")


def check(kit, msvc, work):
    source = HERE / "static_host.c"
    dest = work / "host"
    dest.mkdir()
    host = dest / "host.exe"
    if msvc:
        objects = work / "static"
        subprocess.run(["pwsh", "-NoProfile", "-File", JIT / "tools/build-win64.ps1",
                        "-Compiler", kit / "coffee2.exe", "-Output", objects, "-Static"], check=True)
        archive = objects / "cfjit-static.lib"
        subprocess.run(["cl.exe", "/nologo", "/std:c11", "/O2", "/MT", f"/I{kit}", source,
                        archive, f"/Fe:{host}", "/link", "/stack:33554432"], cwd=work, check=True)
        # The archive writer preserves input bytes, including object timestamps.
        members = ["core.obj", "gates.obj", "worker.obj", "jobs_win.obj", "snapshot.obj"]
        command = [kit / "cfld.exe", "--archive", "-o", "again.lib"]
        subprocess.run([*command, *members], cwd=objects, check=True)
        again = objects / "again.lib"
        assert archive.read_bytes() == again.read_bytes()
        (objects / "truncated.obj").write_bytes((objects / "core.obj").read_bytes()[:32])
        for invalid in (["core.obj", "core.obj"], ["truncated.obj"], ["again.lib"]):
            assert subprocess.run([*command, *invalid], cwd=objects).returncode != 0
            assert archive.read_bytes() == again.read_bytes()
    else:
        archive = kit / "libcfjit-static.a"
        subprocess.run([gcc(), "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-static",
                        "-I", kit, source, archive, "-Wl,--stack,33554432", "-o", host],
                       cwd=work, check=True)
    assert list(dest.iterdir()) == [host]
    subprocess.run([host], cwd=dest, env={**os.environ, "PATH": ""}, check=True, timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kit", type=Path)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--msvc", action="store_true")
    group.add_argument("--mingw", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.kit.resolve(strict=True), args.msvc, Path(tmp))
