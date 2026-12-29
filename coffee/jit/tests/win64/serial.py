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


def check(lib, first, second, with_source):
    def bind(name, *args):
        fn = getattr(lib, "cfjit_" + name)
        fn.argtypes, fn.restype = args, I
        return fn

    assert bind("caps")() == (132 if with_source else 4)
    def exports(name):
        source = Path(__file__).resolve().parents[2] / "windows" / name
        return dict(re.findall(r"^\s*(cfjit_\w+)\s+@(\d+)", source.read_text(), re.M))

    full, serial = exports("cfjit.def"), exports("serial.def")
    assert len(serial) == 13 and serial.items() <= full.items()
    if with_source:
        serial["cfjit_load_source"] = "54"
    else:
        assert not hasattr(lib, "cfjit_load_source")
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
        if with_source:
            compile_unit = bind("load_source", I, P, I, P, I)
            # Reject the handle and length before reading guest memory.
            assert compile_unit(-1, 1, 1, *diag) == -1 and err.value
            assert compile_unit(h, 1, 1048577, *diag) == -1 and err.value
            assert compile_unit(h, None, 1, *diag) == -1 and err.value
            assert compile_unit(h, b"", 0, *diag) == -1 and err.value
            tiny = c.create_string_buffer(b"xy")
            assert compile_unit(h, b"?", 1, tiny, 1) == -101 and tiny.raw == b"\0y\0"
            assert compile_unit(h, b"?", 1, None, 0) == -101
            bad = [
                (b" ", b"empty"),
                (b"foo\0bar", b"NUL"),
                (b"???", b"parse error"),
                (b"from other import f\nc def g() -> int: return f()\n", b"self-contained"),
                (b"c def f() -> int: return missing\n", b"scope error E"),
                (b'c def f() -> int: return "bad"\n', b"type finding E"),
                (b'c def f() -> int:\n    let a = "x"\n    let b = take a\n    return len(a)\n',
                 b"ownership finding E300"),
            ]
            for src, message in bad:
                assert compile_unit(h, src, len(src), *diag) == -101, src
                assert message in err.value, err.value
            src = (b"def twice(x: int) -> int: return x * 2\n"
                   b"c def compute(a: int, b: int) -> int: return twice(a) - b\n")
            storage = c.create_string_buffer(src)
            mod = compile_unit(h, storage, len(src), *diag)
            assert mod > 0 and not err.value, err.value
            c.memset(storage, 0, len(src))
            assert lookup(h, b"compute", 2, token, *diag) == 0
            assert compile_unit(h, b"?", 1, *diag) == -101 and err.value
            assert bound(*invoke) == 0 and result.value == 78
            assert unload(h, mod) == 0 and bound(*invoke) == -2
    finally:
        assert close(h) == 0
    assert bound(*invoke) == -1 and result.value == (78 if with_source else 80)


def main(compiler, dll, with_source):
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
            check(lib, *images, with_source)
        finally:
            _ctypes.FreeLibrary(lib._handle)
    print("serial JIT passed", dll)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:] == ["--source"])
