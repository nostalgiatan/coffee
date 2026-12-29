"""Exercise a threaded source-capable JIT on trusted local input."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
from pathlib import Path
import sys
import threading


def check(path):
    lib = ct.CDLL(str(path.resolve(strict=True)))
    i, p = ct.c_int64, ct.c_void_p

    def bind(name, *args):
        fn = getattr(lib, "cfjit_" + name)
        fn.argtypes, fn.restype = args, i
        return fn

    caps = bind("caps")
    owner_new = bind("owner_new")
    new = bind("new")
    close = bind("close", i)
    load = bind("load_source", i, p, i, p, i)
    metrics = bind("owner_metrics", i, i, p)
    call = bind("call_i64v", i, p, p, i, p, p, i)
    assert caps() & 131 == 131

    def invoke(h, k, offset):
        arg, out = i(-17), i()
        err = ct.create_string_buffer(256)
        name = f"unit_{k}".encode()
        assert call(h, name, ct.byref(arg), 1, ct.byref(out), err, len(err)) == 0, err.value
        assert out.value == -119 + k + offset

    plain = new()
    assert plain > 0
    try:
        source = b"c def unit_0(x: int) -> int: return x * 7\n"
        assert load(plain, source, len(source), None, 0) > 0
        assert load(plain, b"?", 1, None, 0) == -101
        assert load(plain, source, 1048577, None, 0) == -1
        invoke(plain, 0, 0)
    finally:
        assert close(plain) == 0

    gate = threading.Barrier(4, timeout=60)

    def exercise(offset):
        h = owner_new()
        assert h > 0
        err = ct.create_string_buffer(256)
        try:
            data = "".join(
                f"c def unit_{k}(x: int) -> int: return x * 7 + {k + offset}\n\n"
                for k in range(32)).encode()
            source = ct.create_string_buffer(data)
            gate.wait()
            m = load(h, source, len(data), err, len(err))
            assert m > 0, err.value
            ct.memset(source, 0, len(source))
            counts = (i * 8)()
            assert metrics(h, m, counts) == 0 and counts[:3] == [32, 0, 0], counts[:]
            gate.wait()
            invoke(h, offset, offset)
            assert metrics(h, m, counts) == 0 and counts[:3] == [32, 1, 1], counts[:]
            for k in range(8):
                if (offset + k) % 2:
                    bad, diagnostic = b"bad\0unit", b"embedded NUL"
                else:
                    bad, diagnostic = b"from other import name\n", b"source loading requires"
                gate.wait()
                assert load(h, bad, len(bad), err, len(err)) == -101
                assert err.value.startswith(diagnostic), err.value
                invoke(h, 31 - k, offset)
            invalid = b"c def bad() -> int: return missing\n"
            assert load(h, invalid, len(invalid), err, len(err)) == -101
            assert b"scope error" in err.value
            invoke(h, 0, offset)
        finally:
            assert close(h) == 0

    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(exercise, range(4)))
    print("PASS source compilation, managed demand, diagnostics, rollback and concurrent owners")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("checks require assertions")
    check(Path(sys.argv[1]))
