"""Run with python3 -B check_prepared.py LIBRARY demand-512.cflib."""
import ctypes as ct
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys
import threading


def check(library, module):
    lib = ct.CDLL(str(library.resolve(strict=True)))
    integer, pointer = ct.c_int64, ct.c_void_p

    def bind(name, *args):
        f = getattr(lib, "cfjit_" + name)
        f.argtypes, f.restype = args, integer
        return f

    prepare = bind("prepare", pointer, integer, pointer, integer)
    release = bind("prepared_release", integer)
    load = bind("load_prepared", integer, integer, pointer, integer)
    new_owner = bind("owner_new")
    plain = bind("new")
    close = bind("close", integer)
    call = bind("call_i64v", integer, pointer, pointer, integer, pointer, pointer, integer)
    replace = bind("owner_replace", integer, integer, pointer, integer, pointer, integer)
    data = module.read_bytes()
    n = len(data)
    src = ct.create_string_buffer(data)
    err = ct.create_string_buffer(256)

    def invoke(owner, i):
        arg, out = integer(-13), integer()
        name = f"demand_entry_{i:05d}".encode()
        assert call(owner, name, ct.byref(arg), 1, ct.byref(out), None, 0) == 0
        assert out.value == -91 + i + 1

    # The first public operation can be preparation, before any context exists.
    assert release(1) == -1
    key = prepare(src, n, err, len(err))
    assert key > 0, err.value
    ct.memset(src, 0, n)
    assert prepare(src, n, None, 0) == -1
    damaged = bytearray(data)
    damaged[-1] ^= 1
    assert prepare(bytes(damaged), n, None, 0) == -1
    assert prepare(data, n - 1, None, 0) == -1
    ordinary = plain()
    assert ordinary > 0 and load(ordinary, key, None, 0) == -1
    assert close(ordinary) == 0

    owners = [new_owner() for _ in range(4)]
    assert min(owners) > 0
    barrier = threading.Barrier(len(owners), timeout=30)

    def attach(owner):
        barrier.wait()
        generation = load(owner, key, None, 0)
        assert generation > 0
        return generation

    with ThreadPoolExecutor(max_workers=len(owners)) as pool:
        generations = list(pool.map(attach, owners))
    assert len(set(generations)) == len(owners)
    assert release(key) == 0
    assert release(key) == -1
    assert load(owners[0], key, None, 0) == -1
    # Reuse the freed slot before any cold entry is called.
    second = prepare(data, n, None, 0)
    assert second > 0 and second != key
    assert load(owners[0], key, None, 0) == -1
    assert release(second) == 0
    for i, owner in enumerate(owners):
        invoke(owner, 511 - i)
        assert replace(owner, generations[i], src, n, None, 0) < 0
        invoke(owner, i)
        assert close(owner) == 0

    # Keep release concurrent with loading. Both legal orderings must leave
    # a usable owner. A load that wins the lease still owns its cold code.
    def racing_load(owner, gate, token):
        gate.wait()
        result = load(owner, token, None, 0)
        assert result == -1 or result > 0
        if result > 0:
            invoke(owner, 257)

    with ThreadPoolExecutor(max_workers=2) as pool:
        for _ in range(12):
            token = prepare(data, n, None, 0)
            assert token > 0
            gate = threading.Barrier(3, timeout=30)
            owners = [new_owner(), new_owner()]
            assert min(owners) > 0
            futures = [pool.submit(racing_load, h, gate, token) for h in owners]
            gate.wait()
            assert release(token) == 0
            for h, done in zip(owners, futures):
                done.result()
                assert close(h) == 0

    keys = [prepare(data, n, None, 0) for _ in range(64)]
    assert min(keys) > 0 and len(set(keys)) == len(keys)
    assert prepare(data, n, None, 0) == -6
    for token in keys:
        assert release(token) == 0
    token = prepare(data, n, None, 0)
    assert token > 0 and release(token) == 0
    print("PASS prepared snapshot, concurrency, rollback, retirement and slot reuse")


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit(__doc__)
    check(Path(sys.argv[1]), Path(sys.argv[2]))
