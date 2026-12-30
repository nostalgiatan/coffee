"""Exercise a single-coordinator diagnostic library and save indexed load samples."""
import argparse
import ctypes as ct
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempfile

from demand import I64, PTR, compile_image, image_path, name, open_library
from interleaved import WIDTH, cycle
from phase_report import report


def contended(lib, image, count, path):
    """Only the last loaded owner records ticks. Never overlap loads or trace reads."""
    buf = ct.create_string_buffer(2048)
    gate = threading.Barrier(4, timeout=30)

    def release(h):
        gate.wait()
        return lib.close(h)

    with ThreadPoolExecutor(max_workers=4) as pool, path.open("wb") as dest:
        for sample in range(count):
            owners = []
            try:
                for lane in range(4):
                    h = lib.create()
                    assert h > 0 and h not in owners
                    owners.append(h)
                    assert lib.load(h, image, len(image), None, 0) > 0
                    i = (sample + lane) % WIDTH
                    arg, out = I64(sample), I64()
                    assert lib.named(h, name(i).encode(), ct.byref(arg), 1, ct.byref(out), None, 0) == 0
                    assert out.value == 7 * sample + i + 1
                # Rotate submission order so the traced owner is not always last.
                pos = sample % 4
                results = list(pool.map(release, owners[pos:] + owners[:pos]))
                assert results == [0] * 4
                owners.clear()
            finally:
                for h in owners:
                    lib.close(h)
            n = lib.cfjit_trace_read(buf, len(buf))
            assert 0 < n < len(buf) and n == len(buf.value)
            lines = buf.value.splitlines(keepends=True)
            assert len(lines) == 20
            dest.write(b"".join(lines[12:]))


def collect(lib, image, small, count, output, close_output):
    read = lib.cfjit_trace_read
    read.argtypes, read.restype = (PTR, I64), I64
    phases = "prepare copy checksum directory schedule image reserve publish exports snapshot cleanup".split()
    buf = ct.create_string_buffer(2048)
    # Even an invalid first call must neither leak the trace buffer nor
    # expose a partial sample before any owner has been created.
    assert lib.load(0, image, len(image), buf, len(buf)) < 0
    assert read(None, 0) == 0
    owner, other = lib.create(), lib.create()
    assert owner > 0 and other > 0
    assert lib.load(owner, image, len(image), buf, len(buf)) > 0
    assert lib.close(other) == 0
    assert read(buf, len(buf)) > 0 and b"jit.close" not in buf.value
    assert lib.close(owner) == 0
    assert read(buf, len(buf)) > 0 and b"jit.close.cancel" in buf.value
    with output.open("wb") as stream, close_output.open("wb") as closes:
        for index in range(count):
            cycle(lib, image, len(image), index % WIDTH, index - 101)
            size = read(None, 0)
            assert 0 < size < len(buf)
            if not index:
                buf.value = b"untouched"
                assert read(buf, size) == size and buf.value == b"untouched"
            assert read(buf, len(buf)) == size and len(buf.value) == size
            records = [line.split("\t") for line in buf.value.decode("ascii").splitlines()]
            assert all(row[:2] == ["CFTRACE", "1"] and int(row[3]) >= 0 for row in records)
            lines = buf.value.splitlines(keepends=True)
            for root, names, part, dest in (
                ("jit.load", phases, slice(0, 12), stream),
                ("jit.close", ["wait", "detach", "stop", "images", "drop", "unlock", "cancel"], slice(12, None), closes),
            ):
                sample = records[part]
                assert [(row[2], row[4]) for row in sample] == [
                    *(("1", root + "." + phase) for phase in names), ("0", root)]
                assert sum(int(row[3]) for row in sample[:-1]) == int(sample[-1][3])
                dest.write(b"".join(lines[part]))

    # The previous result must not leak into rejected or eager samples.
    corrupt = bytearray(image)
    corrupt[4] ^= 1  # Stored checksum only, leaving the entire body valid.
    h = lib.create()
    assert h > 0
    try:
        err = ct.create_string_buffer(512)
        assert lib.load(h, bytes(corrupt), len(corrupt), err, len(err)) < 0 and err.value
        assert read(None, 0) == 0
        assert lib.load(h, small, len(small), err, len(err)) > 0
        assert read(None, 0) == 0
    finally:
        assert lib.close(h) == 0


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("load trace validation requires assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="compiler or directory of prepared demand images")
    parser.add_argument("--prepared", action="store_true", help="use target images from the cross build")
    parser.add_argument("dll", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--count", type=int, default=1200)
    parser.add_argument("--reader", type=Path, help="write a sibling JSON report using the cfprof trace reader")
    args = parser.parse_args()
    close_output = args.output.with_name(args.output.stem + "-close.cftrace")
    parallel = args.output.with_name(args.output.stem + "-contended.cftrace")
    if args.count < 1:
        parser.error("--count must be positive")
    with tempfile.TemporaryDirectory() as tmp:
        work = args.input.resolve() if args.prepared else Path(tmp).resolve()
        if not args.prepared:
            for width in (1, WIDTH):
                compile_image(args.input.resolve(), work, width)
        lib = open_library(args.dll.resolve())
        image = image_path(work, WIDTH).read_bytes()
        collect(lib, image, image_path(work, 1).read_bytes(), args.count, args.output, close_output)
        contended(lib, image, args.count, parallel)
    for trace in (close_output, parallel):
        with trace.with_suffix(".contention.json").open("wb") as dest:
            subprocess.run([sys.executable, "-B", Path(__file__).with_name("close_contention.py"),
                            trace, "--count", str(args.count)], stdout=dest, check=True, timeout=120)
    if args.reader:
        rows = report(args.reader.resolve(), args.output, args.output.with_suffix(".json"))["rows"]
        assert len(rows) == 12 and all(row["count"] == args.count for row in rows)
        root, = (row for row in rows if row["path"] == "jit.load")
        assert root["self_ns"] == 0
        for trace in (close_output, parallel):
            rows = report(args.reader.resolve(), trace, trace.with_suffix(".json"))["rows"]
            assert len(rows) == 8 and all(row["count"] == args.count for row in rows)
            root, = (row for row in rows if row["path"] == "jit.close")
            assert root["self_ns"] == 0
