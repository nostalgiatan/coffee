"""Test the files in a freshly extracted SDK from an unrelated working directory."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sdk = Path(sys.argv[1]).resolve(strict=True)
fixture = Path(__file__).resolve().parent
windows = os.name == "nt"
mac = sys.platform == "darwin"
binary = sdk if windows else sdk / "bin"
lib = sdk if windows else sdk / "lib"
include = sdk if windows else sdk / "include"
ext = ".exe" if windows else ""
shared = "price.dll" if windows else "libprice.dylib" if mac else "libprice.so"


def run(*args, code=0, env=None):
    p = subprocess.run(args, cwd=work, env=env, text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=120)
    if p.returncode != code:
        raise RuntimeError(f"{args} returned {p.returncode}, expected {code}\n{p.stdout}")
    return p.stdout.strip()


with tempfile.TemporaryDirectory(prefix="Coffee SDK ") as tmp:
    work = Path(tmp)
    clean = dict(os.environ, PATH=str(binary), TMPDIR=tmp, TEMP=tmp, TMP=tmp)
    for key in ("CC", "CXX", "COFFEE_HOME", "COFFEE2", "CFJIT_LIB_DIR", "CFJIT_BIN",
                "CFLAGS", "CPATH", "LIBRARY_PATH", "LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH"):
        clean.pop(key, None)
    compiler = binary / ("coffee2" + ext)
    version = run(compiler, "--version", env=clean).split()[-1]
    for tool in ("coffee2", "cfjit", "cfld", "cfprof", "cflsp", "tea"):
        if run(binary / (tool + ext), "--version", env=clean) != f"{tool} {version}":
            raise RuntimeError(f"{tool} version differs from compiler {version}")
    price = "c def price(quantity: int, cents: int) -> int:\n    return quantity * cents\n"
    (work / "price.cf").write_text(price)
    (work / "main.cf").write_text("def main() -> int:\n    return 42\n")
    run(compiler, "main.cf", "--no-cc" if mac or windows else "--static", "-o", "main" + ext, env=clean)
    run(work / ("main" + ext), code=42, env=clean)
    for name in ("main", "price"):
        run(compiler, name + ".cf", "--emit-lib=runtime", "-o", name + ".cflib", env=clean)
    run(binary / ("cfjit" + ext), "main.cflib", code=42, env=clean)
    # Keep the timeout probe out of the native AOT library.
    (work / "worker.cf").write_text(price + """
let counter = 0
c def spin() -> int:
    while True:
        counter += 1
    return counter
""")
    run(compiler, "worker.cf", "--emit-lib=runtime", "-o", "worker.cflib", env=clean)
    run(compiler, "--check-lib", "price.cflib", "--entry=price", "--signature=(i64,i64)->i64", env=clean)
    record = json.loads(run(compiler, "--inspect-lib", "price.cflib", "--json", env=clean))
    if record["os"] != ("windows" if windows else "macos" if mac else "linux"):
        raise RuntimeError(record)
    wrong = "x86_64-linux" if windows else "x86_64-windows"
    if "target mismatch" not in run(compiler, "--check-lib", "price.cflib", "--target=" + wrong, code=1, env=clean):
        raise RuntimeError("Expected a CFLIB target mismatch")
    run(compiler, "price.cf", "--shared", "-o", shared, env=clean)
    run(sys.executable, "-B", fixture.parents[2] / "ir/tests/check_f64_callbacks.py",
        compiler, env=clean)
    run(sys.executable, "-B", fixture.parents[3] / "library/std/tests/check_tls.py", compiler)
    if not windows and not mac:
        run(compiler, "price.cf", "--pic", "--emit-obj", "-o", "price.o", env=clean)
        linker = binary / "cfld"
        run(compiler, "main.cf", "--emit-obj", "-o", "main.o", env=clean)
        run(linker, "main.o", "-o", "linked", env=clean)
        run(work/"linked", code=42, env=clean)
        target = run(binary/"cfjit", "--print-target", env=clean)
        other = "aarch64-linux" if target == "x86_64-linux" else "x86_64-linux"
        run(linker, "--target=" + other, "main.o", "-o", "other", code=1, env=clean)
        run(linker, "--target=" + other, "--shared", "price.o", code=1, env=clean)
        run(linker, "--target=" + target, "--shared", "price.o", "-o", "relinked.so", env=clean)
        run(linker, "--shared", "main.cf", "-o", "bad.so", code=1, env=clean)
        run(linker, "--shared", "price.o", "-o", "missing/out.so", code=1, env=clean)
        run(linker, "--shared", "price.o", "price.o", code=2, env=clean)
        if (work/"bad.so").exists() or (work/"relinked.so").read_bytes() != (work/shared).read_bytes():
            raise RuntimeError("cfld output mismatch or partial output")
    # Load the native library in a child so Windows releases its mapping before cleanup.
    run(sys.executable, "-I", "-c", """import ctypes, sys
fn = ctypes.CDLL(sys.argv[1]).price
fn.argtypes = [ctypes.c_int64, ctypes.c_int64]
fn.restype = ctypes.c_int64
assert fn(3, 250) == 750
""", work / shared, env=clean)
    env = dict(os.environ, CFJIT_LIB_DIR=str(lib), PATH=str(lib) + os.pathsep + os.environ["PATH"])
    probe = work / "exports.c"
    print(run(sys.executable, "-I", "-B", fixture / "embedding.py", sdk, probe, env=clean))
    run(sys.executable, "-I", "-B", "-c", """import sys, pathlib
sys.path.insert(0, sys.argv[1])
import cfjit
data = pathlib.Path("price.cflib").read_bytes()
with cfjit.Context.owner_new() as ctx:
    assert cfjit.caps() & cfjit.CAP_SOURCE
    ctx.load_source(pathlib.Path("price.cf").read_bytes())
    assert ctx.call_i64("price", 3, 250) == 750
for i in range(32):
    with cfjit.Context() as ctx:
        ctx.load(data)
        assert ctx.call_i64("price", 3, 250) == 750
        try:
            ctx.call_i64("price", 3)
        except cfjit.JitError:
            pass
        else:
            raise AssertionError("wrong arity accepted")
""", sdk / "bindings/python", env=env)
    if not mac:
        run(sys.executable, "-I", "-B", "-c", """import sys, pathlib
sys.path.insert(0, sys.argv[1])
import cfjit
data = pathlib.Path("worker.cflib").read_bytes()
try:
    cfjit.run_i64(data, "spin", mode="worker", timeout_ms=200, exe=sys.argv[2])
except cfjit.JitError as exc:
    assert exc.code == -7, exc
else:
    raise AssertionError("worker failed to time out")
assert cfjit.run_i64(data, "price", 3, 250, mode="worker", timeout_ms=5000, exe=sys.argv[2]) == 750
""", sdk / "bindings/python", binary / ("cfjit" + ext), env=env)
    print("PASS compiler, JIT, shared library and Python")
    print(run(sys.executable, "-I", "-B", fixture / "javascript.py", sdk))
    # Exercise the packaged native subcommand separately from the bootstrap script.
    env.update(TEA_TOOLCHAIN_HOME=str(work / "Empty home"), TEA_TOOLCHAIN_OFFLINE="1")
    env.pop("TEA_TOOLCHAIN", None)
    run(binary / ("tea" + ext), "toolchain", "list", env=env)
    # The following checks compile host code. These tools belong to the host, not the SDK.
    c = ["gcc" if windows else "cc", "-I", include, fixture / "host.c", probe]
    flags = ["-Wl,-stack_size,0x2000000"] if mac else ["-Wl,--stack,33554432"] if windows else []
    if windows:
        run(*c, lib/"libcfjit.dll.a", *flags, "-o", "host.exe")
        run(work/"host.exe", "price.cflib", env=env)
        run(*c, lib/"libcfjit-static.a", "-static", *flags, "-o", "static.exe")
        run(work/"static.exe", "price.cflib", env=dict(clean, PATH=""))
    else:
        for suffix in ("a", "dylib" if mac else "so"):
            run(*c, lib/f"libcfjit.{suffix}", "-pthread", *flags, "-Wl,-rpath," + str(lib), "-o", "host")
            run(work/"host", "worker.cflib", env=env)
    (work/"Cargo.toml").write_text('[package]\nname="sdk-host"\nversion="0.1.0"\nedition="2024"\n'
        + '[dependencies]\ncfjit={path="' + (sdk/"bindings/rust").as_posix() + '"}\n')
    (work/"src").mkdir()
    (work/"src/main.rs").write_bytes((fixture/"host.rs").read_bytes())
    target = ["--target", "x86_64-pc-windows-gnu"] if windows else []
    if flags:
        env["RUSTFLAGS"] = "-C link-arg=" + flags[0]
    run("cargo", "run", "--offline", "--quiet", *target, "--", "price.cflib", env=env)
    if windows:
        env["RUSTFLAGS"] = "-C link-arg=/STACK:33554432"
        run("cargo", "run", "--offline", "--quiet", "--target", "x86_64-pc-windows-msvc",
            "--", "price.cflib", env=env)
    print("PASS C and Rust SDK hosts", version)
