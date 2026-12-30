"""Run python3 -B check_tls.py COFFEE2 on Windows, macOS or glibc Linux.

On macOS add --system-link to test the same object with the system linker.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
from pathlib import Path
import subprocess
import sys
import tempfile
import threading


HERE = Path(__file__).resolve().parent
WORKERS = 12


def build(compiler, work, system_link):
    command = [compiler, HERE.parent / "tools" / "host_tls.cf", "-I", HERE.parents[1],
               "-j", "1", "-O2", "--verify"]
    if sys.platform == "linux" or system_link:
        # Coffee's ELF shared linker currently rejects host imports such as
        # dlopen. Link the Coffee PIC object with ld, without a C compiler.
        obj = work / "tls.o"
        subprocess.run([*command, "--pic", "--emit-obj", "-o", obj],
                       cwd=work, check=True, timeout=120)
        if sys.platform == "darwin":
            library = work / "libtls_probe.dylib"
            link = ["/usr/bin/cc", "-dynamiclib", "-o", library, obj]
        else:
            library = work / "libtls_probe.so"
            link = ["/usr/bin/ld", "-shared", "-Bsymbolic", "-z", "defs",
                    "-z", "noexecstack", "-o", library, obj, "-lc", "-ldl"]
        subprocess.run(link, cwd=work, check=True, timeout=60)
    else:
        library = work / ("tls_probe.dll" if sys.platform == "win32" else "libtls_probe.dylib")
        subprocess.run([*command, "--shared", "-o", library],
                       cwd=work, check=True, timeout=120)
    return library


def exercise(path):
    lib = ct.CDLL(str(path))
    for name, args in (("host_open", []), ("host_run", [ct.c_int64]), ("host_close", [])):
        proc = getattr(lib, name)
        proc.argtypes, proc.restype = args, ct.c_int64
    gate = threading.Barrier(WORKERS, timeout=30)

    def worker(lane):
        gate.wait()
        # Assign disjoint word ranges. The second call reuses the same OS
        # thread and checks that the first call cleared its binding.
        for x in ((lane + 1) * 4096, (lane + 1) * 4096 + 1):
            result = lib.host_run(x)
            if result != x:
                raise RuntimeError(f"TLS lane {lane} returned {result}, expected {x}")

    opened = lib.host_open()
    if opened:
        raise RuntimeError(f"TLS key creation failed: {opened}")
    try:
        with ThreadPoolExecutor(max_workers=WORKERS) as pool:
            list(pool.map(worker, range(WORKERS)))
    finally:
        closed = lib.host_close()
        if closed:
            raise RuntimeError(f"TLS key cleanup failed: {closed}")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--probe":
        exercise(Path(sys.argv[2]))
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("coffee2", type=Path)
        parser.add_argument("--system-link", action="store_true")
        args = parser.parse_args()
        if args.system_link and sys.platform != "darwin":
            parser.error("--system-link selects the alternate macOS linker only")
        with tempfile.TemporaryDirectory() as tmp:
            dll = build(args.coffee2.resolve(strict=True), Path(tmp).resolve(), args.system_link)
            # The child releases the DLL before the parent removes the directory.
            subprocess.run([sys.executable, "-B", Path(__file__).resolve(), "--probe", dll],
                           check=True, timeout=120)
        print(f"PASS {WORKERS} native threads and {WORKERS * 2000} nested TLS calls")
