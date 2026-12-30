"""Exercise a threaded source-capable JIT on trusted local input."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
import os
from pathlib import Path
import sys
import threading


def windows_process_counter():
    """Count even short-lived children of this disposable test process."""
    from ctypes import wintypes as w

    class Accounting(ct.Structure):
        _fields_ = [("times", ct.c_int64 * 4), ("faults", w.DWORD),
                    ("total", w.DWORD), ("active", w.DWORD), ("terminated", w.DWORD)]

    kernel = ct.WinDLL("kernel32", use_last_error=True)
    create = kernel.CreateJobObjectW
    create.argtypes, create.restype = [w.LPVOID, w.LPCWSTR], w.HANDLE
    assign = kernel.AssignProcessToJobObject
    assign.argtypes = [w.HANDLE, w.HANDLE]
    query = kernel.QueryInformationJobObject
    query.argtypes = [w.HANDLE, ct.c_int, w.LPVOID, w.DWORD, w.LPVOID]
    # No limits or kill-on-close. Keep the job until this interpreter exits.
    job = create(None, None)
    if not job or not assign(job, -1):
        raise ct.WinError(ct.get_last_error())

    def count():
        info = Accounting()
        if not query(job, 1, ct.byref(info), ct.sizeof(info), None):
            raise ct.WinError(ct.get_last_error())
        return info.total
    return count


def check_unavailable(bind):
    """All portable process entries share one error contract, including stack arguments."""
    i, p = ct.c_int64, ct.c_void_p
    message = b"process API unavailable on this target"
    out = i(790)
    err = ct.create_string_buffer(len(message) + 8)
    for name, signature in (
        ("call_i64_isolated", "ipiO"), ("run_i64_isolated", "ipipiO"),
        ("call_i64v_isolated", "ippiO"), ("run_i64v_isolated", "ipippiO"),
        ("call_void_isolated", "ippi"), ("run_void_isolated", "ipippi"),
        ("submit_i64v", "ippi"), ("submit_void", "ippi"), ("wait", "iiOi"),
        ("run", "ppippiOiii"), ("run_i64v_worker", "ppippiOi"),
        ("run_void_worker", "ppippii"),
    ):
        fn = bind(name, *(i if c == "i" else p for c in signature), p, i)
        args = [0 if c == "i" else ct.byref(out) if c == "O" else None for c in signature]
        assert fn(*args, None, 1) == -8 and out.value == 790, name
        for n in (1 - (1 << 32), -1, 0, 1, 5, len(message), len(message) + 1, len(err) - 2):
            err.raw = b"!" * len(err)
            assert fn(*args, ct.byref(err, 1), n) == -8 and out.value == 790, (name, n)
            written = message[:n - 1] + b"\0" if n > 0 else b""
            assert err.raw == (b"!" + written).ljust(len(err), b"!"), (name, n, err.raw)
    assert bind("cancel", i, i)(0, 0) == bind("cancel_all", i)(0) == -8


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
    # Every threaded host exposes the common ABI. Unsupported process
    # modes must leave outputs untouched and never invoke a guest.
    if not caps() & 120:
        check_unavailable(bind)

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
        # A short diagnostic may touch only its borrowed span. The next
        # compilation on this thread must start with an empty sink.
        invalid = b"c def bad() -> int: return missing\n"
        full = ct.create_string_buffer(512)
        assert load(plain, invalid, len(invalid), full, len(full)) == -101
        assert b"scope error" in full.value
        for size in (1, 5, 0, 17):
            guard = ct.create_string_buffer(b"!" * 20, 20)
            assert load(plain, invalid, len(invalid), ct.byref(guard, 1), size) == -101
            prefix = full.value[:size - 1] + b"\0" if size else b""
            assert guard.raw == (b"!" + prefix).ljust(20, b"!")
        assert load(plain, source, 1048577, None, 0) == -1
        invoke(plain, 0, 0)
        # A token is usable only on its callback thread and expires on return.
        scoped = bind("with_scope", i, i, p, i, p, p, p, i)
        direct = bind("direct_i64_1", i, i, p)
        seen = []

        def probe(token):
            result = i(123)
            status = direct(token, 6, ct.byref(result))
            return status, result.value

        with ThreadPoolExecutor(max_workers=1) as other:
            @ct.CFUNCTYPE(None, i, p)
            def callback(token, user):
                seen.append((token, other.submit(probe, token).result(), probe(token)))

            assert scoped(plain, 0, b"unit_0", 257, callback, None, None, 0) == 0
        assert len(seen) == 1 and seen[0][1:] == ((-2, 123), (0, 42)), seen
        assert probe(seen[0][0]) == (-2, 123)
    finally:
        assert close(plain) == 0

    # Each name is a prefix of the next. Lengths 1, 65 and 129 share a
    # bucket in the initial 64-slot table. Check both cold and live rows.
    lengths = (1, 2, 7, 8, 9, 31, 32, 33, 63, 64, 65, 127, 128, 129)
    # Leave a primary global before the deferred names in the module pool.
    source = b"let marker = 0\n" + "".join(
        f"c def {'a' * n}(x: int) -> int: return x + {n}\n" for n in lengths).encode()
    h = owner_new()
    assert h > 0
    try:
        err = ct.create_string_buffer(256)
        m = load(h, source, len(source), err, len(err))
        assert m > 0, err.value
        counts = (i * 8)()
        assert metrics(h, m, counts) == 0 and counts[:3] == [len(lengths), 0, 0]
        arg, out = i(-17), i()
        for n in (*reversed(lengths), *lengths):
            assert call(h, b"a" * n, ct.byref(arg), 1, ct.byref(out), err, len(err)) == 0, err.value
            assert out.value == n - 17
        for n in (3, 66, 130):
            assert call(h, b"a" * n, ct.byref(arg), 1, ct.byref(out), err, len(err)) < 0
    finally:
        assert close(h) == 0

    gate = threading.Barrier(4, timeout=60)

    def exercise(offset):
        h = owner_new()
        assert h > 0
        err = ct.create_string_buffer(256)
        try:
            data = "".join(
                f"c def unit_{k}(x: int) -> int: return x * 7 + {k + offset}\n\n"
                for k in range(32)).encode()
            # Give each concurrent parse a different logical bound and
            # a distinct marker in the comment at EOF.
            data += b"#" + bytes([65 + offset]) * (offset * 4096)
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
            for k in range(12):
                case = (offset + k) % 6
                if case == 0:
                    bad, diagnostic = b"bad\0unit", b"embedded NUL"
                elif case == 1:
                    bad, diagnostic = b"from other import name\n", b"source loading requires"
                elif case == 2:
                    bad, diagnostic = b"/* never closed", b"parse error"
                elif case == 3:
                    bad, diagnostic = b"c def bad() -> int: return missing\n", b"scope error"
                elif case == 4:
                    bad = b'c def bad() -> int: return "str"\n'
                    diagnostic = b"type finding E100"
                else:
                    bad = (b"c def bad() -> int:\n    let a = new_buf(int, 2)\n"
                           b"    let b = a\n    return a[0] + b[1]\n")
                    diagnostic = b"ownership finding E302"
                gate.wait()
                assert load(h, bad, len(bad), err, len(err)) == -101
                if case < 2:
                    assert err.value.startswith(diagnostic), err.value
                else:
                    assert diagnostic in err.value, err.value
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
    # Neither PATH nor a configured external worker is required.
    path = Path(sys.argv[1]).resolve(strict=True)
    os.environ["PATH"] = ""
    os.environ["CFJIT_BIN"] = str(path.with_name("absent-worker"))
    if os.name == "posix":
        import resource
        def child_usage():
            return resource.getrusage(resource.RUSAGE_CHILDREN)
    elif os.name == "nt":
        child_usage = windows_process_counter()
    else:
        raise RuntimeError("missing native child process accounting")
    before = child_usage()
    check(path)
    assert child_usage() == before, "unexpected child resource use"
