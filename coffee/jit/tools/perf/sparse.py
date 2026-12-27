"""Measure sparse and exhaustive use with a fresh managed owner per cell."""
import argparse
import ctypes as ct
import csv
import hashlib
from pathlib import Path
import tempfile
import time

from demand import I64, PTR, checked, compile_image, image_path, name, open_library

MATRIX = {10: (1, 5, 10), 100: (1, 10, 100)}
for width in (1000, 10000):
    MATRIX[width] = (1, 10, 100, width // 4, width // 2, width)
MATRIX[100000] = (1, 10, 100, 100000)


def exercise(lib, data, width, calls):
    # Reverse order exercises the last directory record on the first call.
    image = ct.create_string_buffer(data)
    err = ct.create_string_buffer(512)
    state = (I64 * 8)()
    owner = lib.create()
    assert owner > 0
    row = dict(functions=width, calls=calls, image_bytes=len(data),
               sha256=hashlib.sha256(data).hexdigest())
    keys = [name(width - 1 - j).encode() for j in range(calls)]
    try:
        out = I64()
        arg = I64(-39)
        tail = (ct.byref(arg), 1, ct.byref(out), err, len(err))
        cpu = time.process_time_ns()
        start = time.perf_counter_ns()
        module = lib.load(owner, image, len(data), err, len(err))
        loaded = time.perf_counter_ns()
        if module <= 0:
            raise RuntimeError((module, err.value))
        for j, key in enumerate(keys):
            rc = lib.named(owner, key, *tail)
            if j == 0:
                first = time.perf_counter_ns()
            checked(rc, err)
            if out.value != 7 * arg.value + width - j:
                raise ValueError((width, j, out.value))
        finished = time.perf_counter_ns()
        row.update(load_ns=loaded - start, first_ns=first - loaded,
                   load_to_first_ns=first - start, through_calls_ns=finished - start,
                   process_cpu_ns=time.process_time_ns() - cpu)
        if lib.metrics:
            checked(lib.metrics(owner, module, state), err)
            row.update(zip(("total", "decoded", "generated", "mapped_bytes",
                            "background_cpu_ns", "demands", "hot", "speculative"), state))
            if list(state[:3]) != [width, calls, calls] or list(state[5:]) != [calls, 0, 0]:
                raise RuntimeError(f"unexpected work for independent exports: {row}")
            row["executable_bytes"] = lib.executable(owner, module)
            if not 0 < row["executable_bytes"] <= state[3] or state[4] > 0:
                raise RuntimeError(f"unexpected memory or speculation: {row}")
    finally:
        stop = time.perf_counter_ns()
        checked(lib.close(owner), err)
        row["close_ns"] = time.perf_counter_ns() - stop
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("library", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--prepare", metavar="TARGET")
    parser.add_argument("--baseline", action="store_true")
    args = parser.parse_args()
    source, library = args.source.resolve(), args.library.resolve()
    if args.prepare:
        library.mkdir(parents=True, exist_ok=True)
        for width in MATRIX:
            compile_image(source, library, width, args.prepare)
        return
    if not args.output:
        parser.error("supply output CSV")
    lib = open_library(library)
    lib.metrics = None
    if hasattr(lib, "cfjit_owner_metrics"):
        lib.metrics = lib.cfjit_owner_metrics
        lib.metrics.argtypes = [I64, I64, PTR]
        lib.metrics.restype = I64
        lib.executable = lib.cfjit_owner_executable_bytes
        lib.executable.argtypes = [I64, I64]
        lib.executable.restype = I64
    elif not args.baseline:
        raise RuntimeError("candidate did not export the work counters")
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = None
        for width, counts in MATRIX.items():
            if source.is_dir():
                data = image_path(source, width).read_bytes()
            else:
                with tempfile.TemporaryDirectory() as folder:
                    work = Path(folder).resolve()
                    compile_image(source, work, width)
                    data = image_path(work, width).read_bytes()
            for count in counts:
                row = exercise(lib, data, width, count)
                if writer is None:
                    writer = csv.DictWriter(stream, fieldnames=list(row))
                    writer.writeheader()
                writer.writerow(row)
                stream.flush()
                print(width, count, row["load_to_first_ns"], row["through_calls_ns"], flush=True)


if __name__ == "__main__":
    main()
