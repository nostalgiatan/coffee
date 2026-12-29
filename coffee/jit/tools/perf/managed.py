"""Exercise managed materialization and publication against a native shared library."""
import argparse
import concurrent.futures
import ctypes as ct
from pathlib import Path
import subprocess
import tempfile
import threading
import sys
import time

from demand import I64, PTR, Binding, open_library


def prepare(compiler, dest, target):
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "unit.cf"
        (src.parent / "provider.cfc").write_text(
            "c def value_127(x: int) -> int:\n", encoding="ascii")
        provider = "".join(
            f"c def value_{i}(x: int) -> int: return x + {i}\n" for i in range(512))
        # A diamond spans three scratch words. Visit the shared helper
        # through both arms and repeat one edge with a different argument.
        edges = {63: "x + 1", 64: "node_63(x) * 2", 127: "node_63(x) * 3",
                 128: "node_64(x) + node_127(x) + node_64(x + 1)"}
        sources = {
            "provider": provider,
            "pairs": "".join(provider.splitlines(keepends=True)[:78]),
            "prefixed": "let marker = 42\n" + provider.replace("value_", "item_"),
            "boundaries": "".join(
                f"c def node_{i}(x: int) -> int: return {edges.get(i, 'x')}\n"
                for i in range(129)),
            "columns": """c def shift_mul(x: int) -> int: return x * 8 + 28
c def translate(x: int) -> int: return x + 8589934599
c def wide_mul(x: int) -> int: return 17 - x * 8589934599
c def square(x: int) -> int: return x * x + 1
""" + provider,
            "neighbor": provider.replace("value_", "other_"),
            "diamond": """def shared(x: int) -> int: return x + 5
c def left(x: int) -> int: return shared(x) * 2
c def right(x: int) -> int: return shared(x) * 3
""" + provider,
            "special": """c def price(x: int, scale: int) -> int:
    if scale == 0:
        return x - 8
    return x * scale + 7
c def shift(x: int) -> int: return x + 2
""" + provider,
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
        # The mix body is over the default inline budget. Keep an
        # ordinary Coffee call so an optimized group can inline it.
        mixed = """def mix(x: int) -> int:
    let y = (x * 3) ^ 1
    y = (y * 5) ^ 2
    y = (y * 7) ^ 3
    y = (y * 9) ^ 4
    y = (y * 11) ^ 5
    return (y * 13) ^ 6

c def apply(n: int) -> int:
    let x = mix(n + 1)
    for i in 0..n:
        x = mix(x)
    return x
"""
        for level in range(4):
            sources[f"tier{level}"] = mixed + provider
        for name, body in sources.items():
            src.write_text(body, encoding="ascii")
            flags = [f"--target={target}"] if target else []
            opt = "-O" + name[-1] if name.startswith("tier") else "-O1"
            if name in ("diamond", "boundaries"):
                opt = "-O0"
            subprocess.run([compiler, src, "-j", "1", opt, "--verify", *flags,
                            "--emit-lib=runtime", "-o", dest / f"owner-{name}.cflib"],
                           cwd=tmp, check=True, timeout=120)


def exercise(lib, folder):
    def fn(name, *args):
        proc = getattr(lib, "cfjit_" + name)
        proc.argtypes = args
        proc.restype = I64
        return proc

    progress = fn("owner_progress", I64, I64, PTR)
    metrics = fn("owner_metrics", I64, I64, PTR)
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

    def counters(mod):
        stats = (I64 * 4)()
        assert progress(h, mod, stats) == 0 and stats[3] == 0, list(stats)
        return list(stats)

    def apply(n):
        x = n + 1
        for _ in range(n + 1):
            for k in range(1, 7):
                x = (x * (2 * k + 1)) ^ k
        return I64(x).value

    try:
        executable = fn("owner_executable_bytes", I64, I64)
        scoped = fn("with_scope", I64, I64, PTR, I64, PTR, PTR, PTR, I64)
        invoke = fn("scope_i64v", I64, PTR, I64, PTR)
        # A binding resolves its row again after compaction. A live scope
        # holds a real address, so a slab filled inside it must stay put.
        mod = load("provider")
        key, out = Binding(), I64()
        for i in range(17):
            call(f"value_{i}".encode(), 10, i + 10)
        page = executable(h, mod) // 17
        assert page in (4096, 16384)
        assert not lib.bind(h, b"value_16", 1, ct.byref(key), err, len(err))
        for i in range(17, 32):
            call(f"value_{i}".encode(), -3, i - 3)
        assert executable(h, mod) == 17 * page
        assert not lib.bound(h, ct.byref(key), ct.byref(I64(4)), 1, ct.byref(out), err, len(err))
        assert out.value == 20
        observed = []

        @ct.CFUNCTYPE(None, I64, PTR)
        def pinned(token, unused):
            for i in range(33, 48):
                call(f"value_{i}".encode(), 2, i + 2)
            rc = invoke(token, ct.byref(I64(1)), 1, ct.byref(out))
            observed.append((rc, out.value, executable(h, mod)))

        assert not scoped(h, mod, b"value_32", 257, pinned, None, err, len(err))
        assert observed == [(0, 33, 33 * page)], observed
        # The next allocation may retry the missed fold only after the
        # callback has dropped its pin and the registry is quiescent.
        call(b"value_48", 2, 50)
        assert executable(h, mod) == 19 * page
        for i in range(32, 48):
            call(f"value_{i}".encode(), 3, 3 + i)
        # Fill two reservations in a permuted order while a different
        # thread pins an entry in the first, already folded page. The
        # scope spans a third allocation, so a single retry cannot work.
        order = [49 + (i * 17) % 47 for i in range(47)]
        entered, done = threading.Event(), threading.Event()
        observed.clear()

        @ct.CFUNCTYPE(None, I64, PTR)
        def across_blocks(token, unused):
            entered.set()
            if done.wait(20):
                rc = invoke(token, ct.byref(I64(9)), 1, ct.byref(out))
                observed.append((rc, out.value, executable(h, mod)))

        with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
            fut = pool.submit(scoped, h, mod, b"value_16", 257, across_blocks, None, err, len(err))
            try:
                assert entered.wait(20)
                for i in order[:32]:
                    call(f"value_{i}".encode(), 3, i + 3)
                assert executable(h, mod) == 51 * page
            finally:
                done.set()
                assert fut.result(timeout=20) == 0
        assert observed == [(0, 25, 51 * page)], observed
        for i in order[32:]:
            call(f"value_{i}".encode(), -4, i - 4)
        # Sixteen standalone pages, the oldest folded page (outside
        # the metadata window), and one page for the latest 64 slots.
        assert executable(h, mod) == 18 * page
        assert not lib.bound(h, ct.byref(key), ct.byref(I64(4)), 1, ct.byref(out), err, len(err))
        assert out.value == 20
        for i in reversed(range(96)):
            call(f"value_{i}".encode(), -11, i - 11)
        assert unload(h, mod) == 0
        assert lib.bound(h, ct.byref(key), ct.byref(I64(4)), 1, ct.byref(out), err, len(err)) == -2
        # Reuse the owner with different names. Primary globals and
        # tombstones can make root, module row and symbol ID all differ.
        mod = load("prefixed")
        for i in reversed(range(32)):
            call(f"item_{i}".encode(), 11, i + 11)
        assert executable(h, mod) == 17 * page
        for i in range(32):
            call(f"item_{i}".encode(), -5, i - 5)
        assert unload(h, mod) == 0
        column = fn("map_i64", I64, PTR, PTR, I64, PTR, I64, PTR, I64)
        mod = load("columns")
        values = [-(1 << 63), (1 << 63) - 1, -8589934599, 0, 1, -1, 8589934599] * 10
        for name, op in [(b"shift_mul", lambda x: 8*x + 28),
                         (b"translate", lambda x: x + 8589934599),
                         (b"wide_mul", lambda x: 17 - x*8589934599),
                         (b"square", lambda x: x*x + 1)]:
            key = Binding()
            assert not lib.bind(h, name, 1, ct.byref(key), err, len(err))
            # Include unaligned, in-place, disjoint, and shifted overlapping
            # ranges around the eight-row block and its pair and scalar tails.
            for n in (*range(1, 12), 31, 32, 33, 34, 35, 63, 64, 65):
                for offset in (-1, 0, 1, 8, len(values)):
                    for method, target in [(column, name), (lib.batch, ct.byref(key))]:
                        buf = (I64 * (2 * len(values) + 2))(99, *values)
                        expected = list(buf)
                        expected[1+offset:1+offset+n] = [I64(op(x)).value for x in values[:n]]
                        assert not method(h, target, ct.byref(buf, 8), n,
                                          ct.byref(buf, 8*(1+offset)), 1, err, len(err))
                        assert list(buf) == expected, (name, n, offset, list(buf))
        assert unload(h, mod) == 0
        mod = load("diamond")
        rx = executable(h, mod)
        work = (I64 * 8)()
        assert rx >= 0 and executable(h, -1) == -1
        call(b"left", 4, 18)
        assert metrics(h, mod, work) == 0 and list(work[:3]) == [515, 2, 2], list(work)
        assert rx < executable(h, mod) <= work[3] and work[5] == 1
        call(b"right", 4, 27)
        call(b"left", 5, 20)
        assert metrics(h, mod, work) == 0 and work[5] == 2
        assert unload(h, mod) == 0 and executable(h, mod) == -1
        mod = load("boundaries")
        # Each new root decodes its own closure exactly once. Old marks
        # must not hide a dependency from a later root in the same module.
        for demands, (root, result, bodies) in enumerate(
                [(128, 37, 4), (127, 15, 6), (64, 10, 8), (63, 5, 9)], 1):
            for _ in range(2):
                call(f"node_{root}".encode(), 4, result)
            assert metrics(h, mod, work) == 0
            assert list(work[:3]) == [129, bodies, bodies] and work[5] == demands, list(work)
        assert unload(h, mod) == 0
        specialize = fn("load_constant_i64", I64, PTR, I64, PTR, I64, I64, PTR, I64)
        data = image("special")
        raw = ct.create_string_buffer(data)

        def project(key, arity, value):
            return specialize(h, raw, len(data), key, arity, value, err, len(err))

        assert project(b"missing", 1, 4) == -2
        assert project(b"price", 1, 4) == -2
        assert project(b"price", 0, 4) == -1
        for scale in (0, 1, -17, -(1 << 63), (1 << 63) - 1):
            mod = project(b"price", 2, scale)
            assert mod > 0, (mod, err.value)
            assert project(b"price", 2, 5) == -2
            for x in (-37, 0, 234):
                call(b"price", x, I64(x * scale + 7 if scale else x - 8).value)
            assert unload(h, mod) == 0
        mod = project(b"shift", 1, 20)
        fixed = I64()
        assert mod > 0 and not lib.named(h, b"shift", None, 0, ct.byref(fixed), err, len(err))
        assert fixed.value == 22 and unload(h, mod) == 0
        for level in range(4):
            mod = load(f"tier{level}")
            count, ready, upgraded, _ = counters(mod)
            assert count > 1 and ready == upgraded == 0
            key = Binding()
            assert not lib.bind(h, b"apply", 1, ct.byref(key), err, len(err))
            for k in range(128):
                call(b"apply", k % 3, apply(k % 3))
            want = int(level in (1, 2))
            deadline = time.monotonic() + 15
            while True:
                stats = counters(mod)
                if stats[1] == 1 and stats[2] == want:
                    break
                assert time.monotonic() < deadline, (level, stats)
                time.sleep(.001)
            # Existing bindings resolve the same row after tier promotion.
            out = I64()
            assert not lib.bound(h, ct.byref(key), ct.byref(I64(1)), 1, ct.byref(out), err, len(err))
            assert out.value == apply(1)
            assert unload(h, mod) == 0
        mod = load("provider")
        work = (I64 * 8)(*([-5] * 8))
        assert metrics(h, -1, work) == -1 and list(work) == [-5] * 8
        assert metrics(h, mod, work) == 0 and list(work[:3]) == [512, 0, 0], list(work)
        assert lib.budget(h, mod, -1) == -1
        assert lib.budget(h, mod, 1048577) == -1
        dependent = load("dependent")  # an import forces a cold provider
        call(b"use_value", 3, 260)
        assert unload(h, mod) == -2
        assert metrics(h, mod, work) == 0 and list(work[:3]) == [512, 1, 1], list(work)
        assert lib.budget(h, mod, 2) == 0
        deadline = time.monotonic() + 15
        while True:
            assert metrics(h, mod, work) == 0
            if work[7] == 2:
                break
            assert time.monotonic() < deadline, list(work)
            time.sleep(.001)
        assert list(work[:3]) == [512, 3, 3], list(work)
        assert lib.budget(h, mod, 0) == 0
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
        # Reserve no more than the requested number even across a demand
        # hole. Publication may share pages but must preserve every row.
        mod = load("provider")
        assert metrics(h, mod, work) == 0
        primary = work[3]
        call(b"value_15", -4, 11)
        page = executable(h, mod)
        # The first leaf seals the reserved tail without touching globals.
        # Linux keeps the writable data page. Neither fixture references
        # the runtime strings, so retaining a literal page is a regression.
        expected_primary = (2 if sys.platform.startswith("linux") else 1) * page
        assert primary == expected_primary and metrics(h, mod, work) == 0 and work[3] == primary, (primary, page, list(work))
        assert lib.budget(h, mod, 63) == 0
        deadline = time.monotonic() + 15
        while True:
            assert metrics(h, mod, work) == 0
            if work[7] == 63:
                break
            assert time.monotonic() < deadline, list(work)
            time.sleep(.001)
        assert list(work[:3]) == [512, 64, 64] and work[5] == 1, list(work)
        assert page > 0 and executable(h, mod) <= 4 * page
        for i in range(64):
            call(f"value_{i}".encode(), 7, 7 + i)
        call(b"value_64", 4, 68)
        assert metrics(h, mod, work) == 0 and list(work[5:]) == [2, 0, 63]
        assert unload(h, mod) == 0
        # Compile 31 pairs on the worker. This exercises the same grouped
        # image format as a pair of adjacent misses in the demand queue,
        # without relying on thread scheduling. Bind the second entry
        # before its image moves. Cover a full reservation and a tail
        # with one spare writable page, then verify all entry addresses.
        mod = load("pairs")
        assert metrics(h, mod, work) == 0
        primary = work[3]
        for i in range(16):
            call(f"value_{i}".encode(), 5, i + 5)
        for grant in range(2, 63, 2):
            assert lib.budget(h, mod, grant) == 0
            deadline = time.monotonic() + 15
            while True:
                assert metrics(h, mod, work) == 0
                if work[7] == grant:
                    break
                assert time.monotonic() < deadline, list(work)
                time.sleep(.001)
            if grant == 2:
                assert not lib.bind(h, b"value_17", 1, ct.byref(key), err, len(err))
            if grant == 32:
                assert executable(h, mod) == 17 * page
        assert list(work[:3]) == [78, 78, 78] and work[5] == 16, list(work)
        assert executable(h, mod) == 18 * page
        assert primary == expected_primary and work[3] == primary + 17 * page
        assert not lib.bound(h, ct.byref(key), ct.byref(I64(4)), 1, ct.byref(out), err, len(err))
        assert out.value == 21
        for i in reversed(range(78)):
            call(f"value_{i}".encode(), -1, i - 1)
        assert unload(h, mod) == 0
        # Interleave mappings. Releasing one generation may never span a
        # hole occupied by another, even when both grow in address order.
        mod, neighbor = load("provider"), load("neighbor")
        for i in range(24):
            call(f"value_{i}".encode(), 3, i + 3)
            call(f"other_{i}".encode(), 4, i + 4)
        assert unload(h, mod) == 0
        for i in range(24):
            call(f"other_{i}".encode(), -5, i - 5)
        assert unload(h, neighbor) == 0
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
