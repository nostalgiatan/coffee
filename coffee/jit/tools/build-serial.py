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


def build(compiler, output, linker, cc, source=False, trace=False, crt=None, host=None):
    if crt and linker != "coffee":
        raise ValueError("--crt requires --linker coffee")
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
        entry = "windows_entry.cf"
        features = []
        if trace:
            features.append("cfjit.trace")
            shutil.copyfile(WIN / "serial_trace.cf", stage / "serial_trace.cf")
            with (stage / "serial.def").open("a", encoding="ascii") as exports:
                exports.write("    cfjit_trace_read @55\n")
        if source:
            features.append("cfjit.source")
            entry = "source_entry.cf"
            shutil.copyfile(WIN / entry, stage / entry)
            shutil.copyfile(WIN / "source_say.cf", stage / "say.cf")
            with (stage / "serial.def").open("a", encoding="ascii") as exports:
                exports.write("    cfjit_load_source @54\n")
        if source or trace:
            # The front end, tracer and image host share the Win32 namespace.
            rel = Path("std/src/platform/windows")
            std = SRC.parent / "library" / rel
            if source:
                (stage / rel).mkdir(parents=True)
                shutil.copyfile(std / "clock.cf", stage / rel / "clock.cf")
            decls = (stage / "kernel32.cfc").read_text(encoding="utf-8").splitlines()
            for line in (std / "kernel32.cfc").read_text(encoding="utf-8").splitlines():
                if line.startswith(("c def GetSystemTimeAsFileTime(", "c def QueryPerformance")):
                    decls.append(line)
            (stage / "kernel32.cfc").write_text("\n".join(decls) + "\n", encoding="utf-8")
        cmd = [compiler, host or entry, "--target=x86_64-windows", "--verify",
               "--coff-order=source", "-j", "1"]
        if features:
            cmd.append("--features=" + ",".join(features))
        for path in includes:
            cmd.extend(["-I", path])
        if host:
            # Compile the application's main and the imported Coffee JIT as
            # one unit. No DLL import library or external C driver is used.
            env = {**os.environ, "PATH": ""}
            exe = "cfjit-host-static.exe"
            subprocess.run([*cmd, "--emit-obj", "-o", "host.obj"], cwd=stage, env=env, check=True)
            subprocess.run([compiler, "--target=x86_64-windows", "--link-objects", "host.obj",
                            "--no-cc", "--import-lib=kernel32", "-o", exe],
                           cwd=stage, env=env, check=True)
            (stage / exe).replace(output / exe)
            return
        dll = "cfjit-serial.dll"
        if linker == "coffee":
            # Keep every allocator and deallocator on the same runtime.
            cmd.append("--dll-crt=" + (crt or "ucrt-heap"))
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
    parser.add_argument("--crt", choices=("ucrt-heap", "ucrtbase", "msvcrt"),
                        help="runtime for the Coffee linker (default: ucrt-heap)")
    parser.add_argument("--cc", help="link.exe or MinGW GCC path")
    parser.add_argument("--source", action="store_true", help="include the single-unit Coffee front end")
    parser.add_argument("--static-host", type=Path, metavar="HOST.cf",
                        help="build cfjit-host-static.exe from a Coffee host importing source_entry")
    parser.add_argument("--trace", action="store_true", help="record serial JIT phase timings")
    parser.add_argument("--smoke", action="store_true", help="run native tests on Windows x64")
    args = parser.parse_args()
    compiler, output = args.compiler.resolve(), args.output.resolve()
    if args.crt and args.linker != "coffee":
        parser.error("--crt requires --linker coffee")
    host = None
    if args.static_host:
        if not args.source or args.linker != "coffee" or args.cc or args.crt or args.smoke or args.trace:
            parser.error("--static-host requires --source and the Coffee linker without DLL options")
        host = args.static_host.resolve(strict=True)
    build(compiler, output, args.linker, args.cc, args.source, args.trace, args.crt, host)
    if args.smoke:
        subprocess.run([sys.executable, "-B", JIT / "tests/win64/serial.py", compiler,
                        output / "cfjit-serial.dll", *(["--source"] if args.source else []),
                        *(["--trace"] if args.trace else [])], check=True)


if __name__ == "__main__":
    main()
