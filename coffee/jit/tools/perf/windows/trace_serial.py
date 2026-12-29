"""Collect diagnostics in separate DLLs after the uninstrumented comparison."""
import argparse
import ctypes as ct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from phase_report import report

I = ct.c_int64
P = ct.c_void_p
HERE = Path(__file__).resolve().parent


def measure(path, image, out):
    dll = ct.CDLL(str(path))

    def bind(suffix, *types):
        fn = getattr(dll, "cfjit_" + suffix)
        fn.argtypes, fn.restype = types, I
        return fn

    create = bind("new")
    load = bind("load", I, P, I, P, I)
    call = bind("call_i64v", I, P, P, I, P, P, I)
    close = bind("close", I)
    read = bind("trace_read", P, I)
    data = image.read_bytes()
    err = ct.create_string_buffer(512)
    result = I()
    with out.open("wb") as stream:
        for i in range(-8, 200):
            index = (71 * i) % 512
            arg = I(i - 25)
            h = create()
            if h <= 0:
                raise RuntimeError("context creation failed")
            try:
                if load(h, data, len(data), err, len(err)) <= 0:
                    raise RuntimeError(err.value)
                name = f"demand_entry_{index:05d}".encode()
                if call(h, name, ct.byref(arg), 1, ct.byref(result), err, len(err)):
                    raise RuntimeError(err.value)
                if result.value != 7 * arg.value + index + 1:
                    raise ValueError("incorrect traced call")
            finally:
                if close(h):
                    raise RuntimeError("close failed")
            size = read(None, 0)
            if not 0 < size < 65536:
                raise ValueError("missing or oversized JIT trace")
            buf = ct.create_string_buffer(size + 1)
            if read(buf, len(buf)) != size or len(buf.value) != size:
                raise ValueError("inconsistent trace read")
            if i >= 0:
                stream.write(buf.value)


def run(root, round_id, gcc):
    compiler = root / "drivers/candidate.exe"
    image = root / "linkers-512/image.cflib"
    order = ("msvc", "mingw", "coffee")
    for linker in (*order[::1 if round_id == 1 else -1], "msvcrt", "ucrtbase"):
        backend = "coffee" if linker in ("msvcrt", "ucrtbase") else linker
        folder = root / ("trace-" + linker)
        cmd = [sys.executable, "-B", HERE.parents[1] / "build-serial.py",
               "--compiler", compiler, "--output", folder, "--linker", backend, "--trace"]
        if linker in ("msvcrt", "ucrtbase"):
            cmd.extend(["--crt", linker])
        if linker == "mingw":
            cmd.extend(["--cc", gcc])
        subprocess.run(cmd, check=True, timeout=300)
        trace = root / "reports" / (linker + ".cftrace")
        subprocess.run([sys.executable, "-B", __file__, "--sample",
                        folder / "cfjit-serial.dll", image, trace], check=True, timeout=180)
        parsed = report(root / "phase-report.exe", trace, trace.with_suffix(".json"))
        counts = {row["path"]: row["count"] for row in parsed["rows"]}
        for phase in ("jit.load", "jit.call", "jit.close", "jit.close/jit.close.exports",
                      "jit.close/jit.close.release_images", "jit.close/jit.close.modules",
                      "jit.close/jit.close.remaining"):
            if counts.get(phase) != 200:
                raise ValueError(f"incomplete {linker} phase {phase}")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--sample"]:
        measure(*map(Path, sys.argv[2:]))
    else:
        cli = argparse.ArgumentParser(description=__doc__)
        cli.add_argument("root", type=Path)
        cli.add_argument("round", type=int, choices=(1, 2))
        cli.add_argument("gcc", type=Path)
        args = cli.parse_args()
        run(args.root.resolve(), args.round, args.gcc)
