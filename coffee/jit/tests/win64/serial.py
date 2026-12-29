"""Exercise the actual DLL on Win64. No compiler is required at run time."""
import _ctypes
import ctypes as c
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

I, P = c.c_int64, c.c_void_p


def check(lib, first, second):
    def bind(name, *args):
        fn = getattr(lib, "cfjit_" + name)
        fn.argtypes, fn.restype = args, I
        return fn

    assert bind("caps")() == 4
    def exports(name):
        source = Path(__file__).resolve().parents[2] / "windows" / name
        return dict(re.findall(r"^\s*(cfjit_\w+)\s+@(\d+)", source.read_text(), re.M))

    full, serial = exports("cfjit.def"), exports("serial.def")
    assert len(serial) == 13 and serial.items() <= full.items()
    for name, ordinal in serial.items():
        assert c.cast(lib[int(ordinal)], P).value == c.cast(getattr(lib, name), P).value
    for name in (full.keys() - serial.keys()) | {"DllMain", "cfjit_release_globals"}:
        assert not hasattr(lib, name), name
    create = bind("new")
    close = bind("close", I)
    load = bind("load", I, P, I, P, I)
    unload = bind("unload", I, I)
    swap = bind("swap", I, I, P, I, P, I)
    named = bind("call_i64v", I, P, P, I, P, P, I)
    lookup = bind("bind_i64", I, P, I, P, P, I)
    bound = bind("call_bound_i64v", I, P, P, I, P, P, I)
    err = c.create_string_buffer(512)
    diag = err, len(err)
    token = (I * 5)()
    args = (I * 2)(40, 2)
    result = I()
    h = create()
    assert h > 0
    try:
        assert load(h, first, len(first) - 1, *diag) < 0 and err.value
        m = load(h, first, len(first), *diag)
        assert m > 0, err.value
        assert named(h, b"compute", args, 2, c.byref(result), *diag) == 0
        assert result.value == 42
        assert lookup(h, b"compute", 1, token, *diag) == -2
        assert lookup(h, b"compute", 2, token, *diag) == 0
        invoke = h, token, args, 2, c.byref(result), *diag
        result.value = -1
        assert bound(*invoke) == 0 and result.value == 42
        assert swap(h, m, second, len(second) - 1, *diag) < 0
        assert bound(*invoke) == 0 and result.value == 42
        next_id = swap(h, m, second, len(second), *diag)
        assert next_id > 0, err.value
        assert bound(*invoke) == -2 and result.value == 42
        assert lookup(h, b"compute", 2, token, *diag) == 0
        assert bound(*invoke) == 0 and result.value == 80
        assert unload(h, next_id) == 0
        assert bound(*invoke) == -2 and result.value == 80
    finally:
        assert close(h) == 0
    assert bound(*invoke) == -1 and result.value == 80


def main(compiler, dll):
    if not __debug__:
        raise RuntimeError("Assertions required")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        images = []
        for op in ("+", "*"):
            source = work / "module.cf"
            source.write_text("c def compute(a: int, b: int) -> int:\n"
                              f"    return a {op} b\n", encoding="utf8")
            out = work / "module.cflib"
            subprocess.run([compiler, source, "--target=x86_64-windows", "--verify",
                            "--emit-lib=runtime", "-j", "1", "-o", out], check=True)
            images.append(out.read_bytes())
    os.environ["PATH"] = ""
    for _ in range(3):
        lib = c.CDLL(str(dll))
        try:
            check(lib, *images)
        finally:
            _ctypes.FreeLibrary(lib._handle)
    print("serial JIT passed", dll)


if __name__ == "__main__":
    main(*(Path(arg).resolve() for arg in sys.argv[1:]))
