"""Run a native smoke test or prepare its objects for a matching native runner."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from hybrid import build, compile_cf, declarations

HERE = Path(__file__).resolve().parent
INCLUDE = HERE.parents[1] / "include"


def prepare(compiler, dest, target):
    for bad in ("c def borrow(x: &int) -> int:", "c def mixed(x: int) -> float:",
                "c def take_str(take x: str) -> void:", "c def broken("):
        try:
            list(declarations(bad))
        except ValueError:
            continue
        raise RuntimeError(f"unsupported declaration accepted: {bad}")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        bundle = root / "current"
        info = build(compiler, HERE / "provider.cf", bundle, target)
        if [e["signature"] for e in info["imports"]] != ["(i64,i64)->i64", "(f64)->f64"]:
            raise ValueError(info)
        target = info["target"]
        compile_cf(compiler, HERE / "plugin.cf", bundle / "hybrid_plugin.cflib",
                   target, [bundle], runtime=True)
        compile_cf(compiler, HERE / "caller.cf", bundle / "hybrid_caller.o", target, [INCLUDE])

        # Build the incompatible caller with the same generator. Its stale
        # declaration must fail resolution, before it can call any native body.
        old = root / "old"
        provider = root / "old.cf"
        provider.write_text("c def aot_price(x: int) -> int: return x * 7\n", encoding="ascii")
        build(compiler, provider, old, target)
        stale = old / "stale.cf"
        stale.write_text("from hybrid_api import aot_price\n"
                         "c def quote(x: int) -> int: return aot_price(x)\n", encoding="ascii")
        compile_cf(compiler, stale, old / "hybrid_stale.cflib", target, [old], runtime=True)
        for image in (old / "hybrid_stale.cflib", bundle / "hybrid_plugin.cflib"):
            subprocess.run([compiler, "--check-lib", image, f"--target={target}", "--entry=quote",
                            "--signature=(i64)->i64"], cwd=root, check=True, timeout=120)
        dest.mkdir(parents=True, exist_ok=True)
        for name in ("hybrid_imports.h", "hybrid_imports.json", "hybrid_provider.o",
                     "hybrid_caller.o", "hybrid_plugin.cflib"):
            shutil.copyfile(bundle / name, dest / name)
        shutil.copyfile(old / "hybrid_stale.cflib", dest / "hybrid_stale.cflib")


def exercise(folder, library, work):
    manifest = json.loads((folder / "hybrid_imports.json").read_text(encoding="ascii"))
    system = {"linux": "linux", "darwin": "macos", "win32": "windows"}[sys.platform]
    cpu = platform.machine().lower()
    arch = {"amd64": "x86_64", "arm64": "aarch64"}.get(cpu, cpu)
    if manifest["target"] != f"{arch}-{system}":
        raise ValueError(f"wrong native runner for {manifest['target']}")
    env = os.environ.copy()
    objects = [folder / "hybrid_provider.o", folder / "hybrid_caller.o"]
    if system == "windows":
        exe = work / "host.exe"
        cmd = ["cl.exe", "/nologo", "/std:c11", "/O2", "/D_CRT_SECURE_NO_WARNINGS",
               f"/I{folder}", f"/I{INCLUDE}", HERE / "host.c", "/Fe:host.exe",
               "/link", *objects, library.with_suffix(".lib"), "/stack:33554432"]
        env["PATH"] = str(library.parent) + os.pathsep + env["PATH"]
    else:
        exe = work / "host"
        cmd = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
               "-I", folder, "-I", INCLUDE, HERE / "host.c", *objects, library,
               "-pthread", "-o", exe]
        if system == "macos":
            cmd.append("-Wl,-stack_size,0x2000000")
            env["DYLD_LIBRARY_PATH"] = str(library.parent)
    subprocess.run(cmd, cwd=work, check=True, timeout=120)
    subprocess.run([exe, folder / "hybrid_plugin.cflib", folder / "hybrid_stale.cflib"],
                   cwd=work, env=env, check=True, timeout=60)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="coffee2 or a prepared directory")
    parser.add_argument("library", type=Path, help="native libcfjit or --prepare output directory")
    parser.add_argument("--prepare", metavar="TARGET")
    args = parser.parse_args()
    source, library = args.source.resolve(), args.library.resolve()
    if args.prepare:
        prepare(source, library, args.prepare)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            if source.is_file():
                prepare(source, work, None)
                source = work
            exercise(source, library, work)
