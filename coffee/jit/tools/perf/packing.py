"""Cold serial and concurrent traversals of the same independent exports."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
from queue import SimpleQueue
import sys
from threading import Barrier
from time import perf_counter_ns as clock, sleep

from demand import I64, PTR, checked, name

WIDTH = 512
READERS = 8
ORDERS = ("forward", "reverse", "stride", "forward")
PERIODS = {"pair": (1, 7), "mixed": (11, -4, 2), "reverse4": (-9, 2, -6, 1)}


def history(lib, image, size, patterns=None):
    """Train on two complete periods, then spend the same four-root grant."""
    rows = []
    err = ct.create_string_buffer(512)
    metrics = lib.cfjit_owner_metrics
    metrics.argtypes, metrics.restype = [I64, I64, PTR], I64
    values = (I64 * 8)()
    arg, out = I64(5), I64()

    def call(i):
        checked(lib.named(owner, name(i).encode(), ct.byref(arg), 1,
                          ct.byref(out), err, len(err)), err)
        if out.value != 36 + i:
            raise ValueError((i, out.value))

    def stats():
        checked(metrics(owner, module, values), err)
        return tuple(values)

    for step, deltas in (patterns or {k: (k,) for k in (1, -1, 3)}).items():
        training = 1 + 2 * len(deltas)
        total_calls = training + 4
        for trial in range(10):
            owner = lib.create()
            if owner <= 0:
                raise RuntimeError("history owner")
            try:
                module = lib.load(owner, image, size, err, len(err))
                if module <= 0:
                    raise RuntimeError(err.value)
                start = WIDTH // 2 + (trial - 5) * 13
                sequence = [start]
                for i in range(total_calls - 1):
                    sequence.append(sequence[-1] + deltas[i % len(deltas)])
                if len(set(sequence)) != total_calls or min(sequence) < 0 or max(sequence) >= WIDTH:
                    raise ValueError("invalid cold sequence")
                for index in sequence[:training]:
                    call(index)
                if stats()[5:] != (training, 0, 0):
                    raise ValueError("unbudgeted prefetch")
                checked(lib.budget(owner, module, 4), err)
                deadline = clock() + 15_000_000_000
                while stats()[7] != 4:
                    if clock() >= deadline:
                        raise RuntimeError("prefetch timeout")
                    sleep(.0002)
                before = clock()
                for index in sequence[training:]:
                    call(index)
                elapsed = clock() - before
                total, decoded, generated, _, _, demand, hot, spec = stats()
                if (total != WIDTH or not training <= demand <= total_calls or hot or spec != 4
                        or decoded != generated or generated != demand + spec):
                    raise ValueError("history work mismatch")
                rows.append(dict(step=step, trial=trial, hits=total_calls - demand,
                                 speculative=spec, next_four_ns=elapsed))
            finally:
                checked(lib.close(owner), err)
    return rows


def validate(row):
    page, rx = row["page_bytes"], row["executable_bytes"]
    mapped, completed = row["mapped_bytes"], row["demands"]
    if (row["total"] != WIDTH or row["decoded"] != completed or row["generated"] != completed
            or row["hot"] or row["speculative"] or page not in (4096, 16384)
            or not 0 < rx <= completed * page or rx > mapped or rx % page
            or row["background_cpu_ns"] < -1):
        raise ValueError(f"invalid cold traversal counters: {row}")


def traverse(lib, image, size):
    """Reload on one owner. Retest every entry before retiring each generation."""
    metrics = lib.cfjit_owner_metrics
    metrics.argtypes, metrics.restype = [I64, I64, PTR], I64
    executable = lib.cfjit_owner_executable_bytes
    executable.argtypes, executable.restype = [I64, I64], I64
    unload = lib.cfjit_unload
    unload.argtypes, unload.restype = [I64, I64], I64
    page = 16384 if sys.platform == "darwin" else 4096
    keys = [name(i).encode() for i in range(WIDTH)]
    err = ct.create_string_buffer(512)
    rows = []
    owner = lib.create()
    if owner <= 0:
        raise RuntimeError("owner creation failed")

    def counters(module, completed):
        values = (I64 * 8)()
        checked(metrics(owner, module, values), err)
        row = dict(zip(("total", "decoded", "generated", "mapped_bytes", "background_cpu_ns",
                        "demands", "hot", "speculative"), values))
        row.update(page_bytes=page, executable_bytes=executable(owner, module))
        validate(row)
        if row["demands"] != completed:
            raise ValueError(f"expected {completed} completed demands: {row}")
        return row

    def call(i, x):
        arg, out = I64(x), I64()
        error = ct.create_string_buffer(512)
        checked(lib.named(owner, keys[i], ct.byref(arg), 1, ct.byref(out), error, len(error)), error)
        if out.value != x * 7 + i + 1:
            raise ValueError((i, x, out.value))

    def consume(queue, gate):
        gate.wait()
        for i in iter(queue.get, None):
            call(i, -11)

    try:
        with ThreadPoolExecutor(max_workers=READERS) as pool:
            for trial, order in enumerate(ORDERS):
                indices = list(range(WIDTH))
                if order == "reverse":
                    indices.reverse()
                elif order == "stride":
                    indices = [(i * 129) % WIDTH for i in indices]
                for readers in ((1, READERS) if trial % 2 == 0 else (READERS, 1)):
                    module = lib.load(owner, image, size, err, len(err))
                    if module <= 0:
                        raise RuntimeError((module, err.value))
                    if readers == 1:
                        start = clock()
                        for n, i in enumerate(indices, 1):
                            call(i, -11)
                            if n in (1, 255, 256, 257):
                                counters(module, n)
                    else:
                        queue = SimpleQueue()
                        for i in indices:
                            queue.put(i)
                        gate = Barrier(readers + 1, timeout=30)
                        futures = [pool.submit(consume, queue, gate) for _ in range(readers)]
                        for _ in futures:
                            queue.put(None)
                        start = clock()
                        gate.wait()
                        for future in futures:
                            future.result(timeout=30)
                    elapsed = clock() - start
                    for i in reversed(indices):
                        call(i, 23)
                    row = counters(module, WIDTH)
                    start = clock()
                    rc = unload(owner, module)
                    retired = clock() - start
                    checked(rc, err)
                    stale = (I64 * 8)(*range(8))
                    if (metrics(owner, module, stale) != -1 or list(stale) != list(range(8))
                            or executable(owner, module) != -1):
                        raise RuntimeError("retired module still exposes counters")
                    rows.append(dict(trial=trial, order=order, readers=readers,
                                     traversal_ns=elapsed, unload_ns=retired, **row))
    finally:
        checked(lib.close(owner), err)
    return rows
