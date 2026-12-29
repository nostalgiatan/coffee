"""Exercise the actual DLL on Win64. No compiler is required at run time."""
import _ctypes
import argparse
import ctypes as c
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

I, P = c.c_int64, c.c_void_p


def check_trace(bind, first, with_source):
    read = bind("trace_read", P, I)
    close = bind("close", I)
    h = bind("new")()
    assert h > 0 and read(None, 0) == 0
    load = bind("load_source" if with_source else "load", I, P, I, P, I)
    unit = b"c def compute(x: int, y: int) -> int: return x + y\n" if with_source else first
    assert load(h, b"?", 1, None, 0) < 0 and read(None, 0) == 0
    assert load(h, unit, len(unit), None, 0) > 0
    args, out = (I * 2)(40, 2), I()
    token = (I * 5)()
    if with_source:
        assert bind("bind_i64", I, P, I, P, P, I)(h, b"compute", 2, token, None, 0) == 0
    call = bind("call_bound_i64v" if with_source else "call_i64v", I, P, P, I, P, P, I)

    def snapshot():
        size = read(None, 0)
        assert 0 < size < 4096
        buf = c.create_string_buffer(b"x" * (size + 1))
        assert read(buf, size) == size and buf.value == b"x" * (size + 1)
        assert read(buf, size + 1) == size and len(buf.value) == size
        return buf.value.decode("ascii")

    invoke = h, token if with_source else b"compute", args
    assert call(*invoke, 1, c.byref(out), None, 0) < 0
    assert "jit.call" not in snapshot()
    assert call(*invoke, 2, c.byref(out), None, 0) == 0 and out.value == 42
    before = snapshot()
    assert call(*invoke, 2, c.byref(out), None, 0) == 0 and snapshot() == before
    assert close(h) == 0
    records = snapshot().splitlines()
    for root, children in [
        ("jit.load", ["source" if with_source else "prepare", "decode", "codegen", "publish"]),
        ("jit.call", ["resolve", "execute", "release"]),
        ("jit.close", ["prepare", "release_images", "exports", "modules", "remaining"]),
    ]:
        elapsed = 0
        for suffix in [*children, ""]:
            phase = f"{root}.{suffix}" if suffix else root
            tag, version, depth, ns, name = records.pop(0).split("\t")
            assert (tag, version, depth, name) == ("CFTRACE", "1", "1" if suffix else "0", phase)
            assert ns.isdecimal()
            if suffix:
                elapsed += int(ns)
            else:
                assert int(ns) == elapsed
    assert not records


def check(lib, first, second, with_source, with_trace):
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
    if with_trace:
        serial["cfjit_trace_read"] = "55"
    else:
        assert not hasattr(lib, "cfjit_trace_read")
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
    if with_trace:
        check_trace(bind, first, with_source)


def main(compiler, dll, with_source, with_trace):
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
            check(lib, *images, with_source, with_trace)
        finally:
            _ctypes.FreeLibrary(lib._handle)
    print("serial JIT passed", dll)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("dll", type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--trace", action="store_true")
    options = parser.parse_args()
    main(options.compiler.resolve(), options.dll.resolve(), options.source, options.trace)
