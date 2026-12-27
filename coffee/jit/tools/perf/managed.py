"""Exercise managed materialization and publication against a native shared library."""
import argparse
import concurrent.futures
import ctypes as ct
from pathlib import Path
import subprocess
import tempfile
import threading

from demand import I64, PTR, Binding, open_library


def prepare(compiler, dest, target):
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "unit.cf"
        (src.parent / "provider.cfc").write_text(
            "c def value_127(x: int) -> int:\n", encoding="ascii")
        provider = "".join(
            f"c def value_{i}(x: int) -> int: return x + {i}\n" for i in range(512))
        sources = {
            "provider": provider,
            "replacement": provider.replace("+ 127\n", "+ 128\n"),
            "dependent": "from provider import value_127 of c\n"
                         "c def use_value(x: int) -> int: return value_127(x) * 2\n",
            "partial": "c def value_0(x: int) -> int: return x - 1\n",
            "state": """let total = 0
c def bump(x: int) -> int:
    total += x
    return total
c def recurse(x: int) -> int:
    if x <= 1:
        return 1
    return x * recurse(x - 1)
c def twice(x: int) -> int: return x * 2
c def four(x: int) -> int: return twice(twice(x))
""" + provider,
        }
        for name, body in sources.items():
            src.write_text(body, encoding="ascii")
            flags = [f"--target={target}"] if target else []
            subprocess.run([compiler, src, "-j", "1", "-O1", "--verify", *flags,
                            "--emit-lib=runtime", "-o", dest / f"owner-{name}.cflib"],
                           cwd=tmp, check=True, timeout=120)


def exercise(lib, folder):
    def fn(name, *args):
        proc = getattr(lib, "cfjit_" + name)
        proc.argtypes = args
        proc.restype = I64
        return proc

    unload = fn("unload", I64, I64)
    replace = fn("owner_replace", I64, I64, PTR, I64, PTR, I64)
    drain = fn("owner_drain", I64)
    h = lib.create()
    assert h > 0
    err = ct.create_string_buffer(200)

    def image(name):
        return (folder / f"owner-{name}.cflib").read_bytes()

    def load(name):
        data = image(name)
        buf = ct.create_string_buffer(data)
        mod = lib.load(h, buf, len(data), err, len(err))
        ct.memset(buf, 0, len(data))
        assert mod > 0, err.value
        return mod

    def call(key, arg, expected):
        error = ct.create_string_buffer(200)
        out = I64(-99)
        rc = lib.named(h, key, ct.byref(I64(arg)), 1, ct.byref(out), error, len(error))
        assert rc == 0 and out.value == expected, (key, rc, out.value, error.value)

    def swap(mod, name):
        data = image(name)
        return replace(h, mod, data, len(data), err, len(err))

    try:
        mod = load("provider")
        dependent = load("dependent")  # an import forces a cold provider
        call(b"use_value", 3, 260)
        assert unload(h, mod) == -2
        key = Binding()
        assert lib.bind(h, b"value_127", 1, ct.byref(key), err, len(err)) == 0
        assert swap(mod, "partial") == -5
        call(b"use_value", 3, 260)
        nxt = swap(mod, "replacement")
        assert nxt > 0 and drain(h) == 0, err.value
        call(b"use_value", 3, 262)
        out = I64(-99)
        assert lib.bound(h, ct.byref(key), ct.byref(I64(3)), 1, ct.byref(out), err, len(err)) == -2
        assert out.value == -99 and err.value
        assert unload(h, dependent) == 0 and unload(h, nxt) == 0
        mod = load("state")
        call(b"bump", 5, 5)
        call(b"four", 5, 20)
        call(b"recurse", 5, 120)
        call(b"bump", 3, 8)
        assert unload(h, mod) == 0
        # Exceed the scheduler's simultaneous group limit. Hidden duplicate
        # exports cannot capture another generation's row on teardown.
        handles = [load("provider") for _ in range(18)]
        for other in reversed(handles[1:]):
            assert unload(h, other) == 0
        call(b"value_511", 8, 519)
        assert unload(h, handles[0]) == 0

        gate = threading.Barrier(4, timeout=20)

        def demand(index):
            gate.wait()
            call(f"value_{index}".encode(), 3, index + 3)

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            for i in range(20):
                mod = load("provider")
                list(pool.map(demand, [0, 0, 255, 511]))
                if i % 2:
                    mod = swap(mod, "replacement")
                    assert mod > 0, err.value
                    call(b"value_127", 1, 129)
                assert unload(h, mod) == 0
            # A retirement racing a cold demand must allow the reader
            # to use either live generation without a transient failure.
            for _ in range(12):
                mod = load("provider")
                futures = [pool.submit(demand, index) for index in (0, 255, 511)]
                gate.wait()
                new = swap(mod, "replacement")
                assert new > 0, err.value
                for future in futures:
                    future.result(timeout=20)
                assert unload(h, new) == 0
        load("provider")
        call(b"value_0", 3, 3)
    finally:
        assert lib.close(h) == 0
    print("managed publication, rollback, retirement and concurrent first calls passed")


def main():
    if not __debug__:
        raise RuntimeError("requires Python assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("library", type=Path)
    parser.add_argument("--prepare", metavar="TARGET")
    args = parser.parse_args()
    src, lib = args.source.resolve(), args.library.resolve()
    if args.prepare:
        prepare(src, lib, args.prepare)
    elif src.is_dir():
        exercise(open_library(lib), src)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            prepare(src, Path(tmp), None)
            exercise(open_library(lib), Path(tmp))


if __name__ == "__main__":
    main()
