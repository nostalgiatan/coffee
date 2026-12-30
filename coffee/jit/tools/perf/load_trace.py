"""Exercise a single-coordinator diagnostic library and save indexed load samples."""
import argparse
import ctypes as ct
from pathlib import Path
import tempfile

from demand import I64, PTR, compile_image, image_path, open_library
from interleaved import WIDTH, cycle
from phase_report import report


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
                ("jit.close", ["detach", "stop", "images", "drop", "modules", "cancel"], slice(12, None), closes),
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
    if args.count < 1:
        parser.error("--count must be positive")
    with tempfile.TemporaryDirectory() as tmp:
        work = args.input.resolve() if args.prepared else Path(tmp).resolve()
        if not args.prepared:
            for width in (1, WIDTH):
                compile_image(args.input.resolve(), work, width)
        collect(open_library(args.dll.resolve()), image_path(work, WIDTH).read_bytes(),
                image_path(work, 1).read_bytes(), args.count, args.output, close_output)
    if args.reader:
        rows = report(args.reader.resolve(), args.output, args.output.with_suffix(".json"))["rows"]
        assert len(rows) == 12 and all(row["count"] == args.count for row in rows)
        root, = (row for row in rows if row["path"] == "jit.load")
        assert root["self_ns"] == 0
        rows = report(args.reader.resolve(), close_output, close_output.with_suffix(".json"))["rows"]
        assert len(rows) == 7 and all(row["count"] == args.count for row in rows)
        root, = (row for row in rows if row["path"] == "jit.close")
        assert root["self_ns"] == 0
