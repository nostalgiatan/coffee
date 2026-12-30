"""Exercise independent registry slots, including stale calls after reuse."""
import argparse
import ctypes as ct
import json
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from time import perf_counter_ns

from demand import I64, name, open_library, summary


def exercise(library, data, threads, rounds):
    lib = open_library(library.resolve(strict=True))
    start = threading.Barrier(threads, timeout=30)

    def worker(lane):
        old = 0
        samples = []
        handles = set()
        arg, out = I64(lane + 1), I64()
        start.wait()
        for turn in range(rounds):
            owner = lib.create()
            assert owner > 0 and owner not in handles
            handles.add(owner)
            try:
                assert lib.load(owner, data, len(data), None, 0) > 0
                index = (turn * 71 + lane) % 512
                args = (name(index).encode(), ct.byref(arg), 1, ct.byref(out), None, 0)
                if old:
                    out.value = -99
                    assert lib.named(old, *args) < 0 and out.value == -99
                    assert lib.close(old) == -1
                assert lib.named(owner, *args) == 0
                assert out.value == 7 * arg.value + index + 1
            finally:
                before = perf_counter_ns()
                status = lib.close(owner)
                samples.append(perf_counter_ns() - before)
                assert status == 0
            old = owner
        assert lib.close(old) == -1
        return handles, samples

    with ThreadPoolExecutor(max_workers=threads) as pool:
        results = list(pool.map(worker, range(threads)))
    assert len(set().union(*(keys for keys, _ in results))) == threads * rounds
    return dict(threads=threads, rounds=rounds,
                close_ns=summary([ns for _, samples in results for ns in samples]))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("requires assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("image", type=Path, help="the demand-512.cflib fixture")
    parser.add_argument("--threads", type=int, choices=range(1, 17), default=4)
    parser.add_argument("--rounds", type=int, default=100)
    args = parser.parse_args()
    if args.rounds < 2:
        parser.error("at least two rounds are required for handle reuse")
    print(json.dumps(exercise(args.library, args.image.read_bytes(), args.threads, args.rounds)))
