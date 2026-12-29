"""Build the single-coordinator, trusted Win64 JIT from Coffee sources."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

JIT = Path(__file__).resolve().parents[1]
SRC = JIT.parent
WIN = JIT / "windows"
PLATFORM = SRC / "platform/windows"


def build(compiler, output, linker, cc):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as work:
        stage = Path(work)
        for unit in ("embed_core", "embed_config", "loader", "lazy"):
            shutil.copyfile(JIT / "src" / (unit + ".cf"), stage / (unit + ".cf"))
        for unit in ("image_host.cf", "kernel32.cfc"):
            shutil.copyfile(PLATFORM / unit, stage / unit)
        for unit in ("windows_entry.cf", "serial.def"):
            shutil.copyfile(WIN / unit, stage / unit)
        includes = [stage, PLATFORM]
        includes.extend(SRC / unit / "src" for unit in
                        ("jit", "ld", "driver", "ir", "own", "types", "sema", "parser", "lexer"))
        cmd = [compiler, "windows_entry.cf", "--target=x86_64-windows", "--verify",
               "--coff-order=source", "-j", "1"]
        for path in includes:
            cmd.extend(["-I", path])
        dll = "cfjit-serial.dll"
        if linker == "coffee":
            subprocess.run([*cmd, "--shared", "--dll-entry=DllMain", "--dll-def=serial.def",
                            "-o", dll], cwd=stage, env={**os.environ, "PATH": ""}, check=True)
        else:
            subprocess.run([*cmd, "--emit-obj", "-o", "core.obj"], cwd=stage, check=True)
            if linker == "msvc":
                link = [cc or "link.exe", "/nologo", "/dll", "/def:serial.def",
                        "/out:" + dll, "core.obj", "kernel32.lib", "msvcrt.lib", "oldnames.lib"]
            else:
                link = [cc or os.getenv("CC") or "x86_64-w64-mingw32-gcc", "-shared", "-static",
                        "-Wl,--no-insert-timestamp", "core.obj", "serial.def", "-o", dll]
            subprocess.run(link, cwd=stage, check=True)
        (stage / dll).replace(output / dll)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--linker", choices=("coffee", "msvc", "mingw"), default="coffee")
    parser.add_argument("--cc", help="link.exe or MinGW GCC path")
    parser.add_argument("--smoke", action="store_true", help="run native tests on Windows x64")
    args = parser.parse_args()
    compiler, output = args.compiler.resolve(), args.output.resolve()
    build(compiler, output, args.linker, args.cc)
    if args.smoke:
        subprocess.run([sys.executable, "-B", JIT / "tests/win64/serial.py", compiler,
                        output / "cfjit-serial.dll"], check=True)


if __name__ == "__main__":
    main()
