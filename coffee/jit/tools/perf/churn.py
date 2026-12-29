"""Repeat short cycles in fresh processes, outside the primary probe."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

if sys.platform != "win32":
    import resource

from demand import compile_image, image_path, open_library, short_cycles, summary


def trace_cycles(lib, data, count):
    """Separate diagnostic pass. Never mix instrumented rows into A/B percentiles."""
    marks = []

    def mark():
        cpu = time.thread_time_ns()
        wall = time.perf_counter_ns()
        marks.append(cpu)
        return wall

    rows = short_cycles(lib, data, count, clock=mark)["samples_ns"]
    # Each iteration has five boundaries. Drop the same warmup as short_cycles.
    if len(marks) != 5 * (len(rows) + 1):
        raise ValueError("unexpected cycle boundaries")
    for j, row in enumerate(rows, start=1):
        i = 5 * j
        for offset, phase in enumerate(("open", "load", "first", "close")):
            row[phase + "_cpu"] = marks[i + offset + 1] - marks[i + offset]
    return rows


def sample(side, path, count):
    data = path.read_bytes()
    library = {"win32": "cfjit.dll", "darwin": "libcfjit.dylib"}.get(sys.platform, "libcfjit.so")
    lib = open_library(Path(side).resolve() / library)
    if sys.platform != "win32":
        before = resource.getrusage(resource.RUSAGE_SELF)
    start = time.process_time_ns()
    rows = short_cycles(lib, data, count)["samples_ns"]
    cpu = time.process_time_ns() - start
    faults = ("NA", "NA")
    if sys.platform != "win32":
        after = resource.getrusage(resource.RUSAGE_SELF)
        faults = after.ru_minflt - before.ru_minflt, after.ru_majflt - before.ru_majflt
    times = [statistics.median(r[k] for r in rows) for k in ("load", "first", "close", "cycle")]
    tails = [summary([r[k] for r in rows])[q] for k in ("first", "close", "cycle")
             for q in ("p95", "p99")]
    # Keep the original batch and its fault/CPU accounting intact. Save
    # individual observations so a slow block can be distinguished from
    # a change affecting every fresh process. Never filter outliers.
    batches = [rows]
    if count == 512:
        batches.append(short_cycles(lib, data, count)["samples_ns"])
    # Windows thread accounting is too coarse for these microsecond phases.
    trace = trace_cycles(lib, data, count) if count == 512 and sys.platform != "win32" else []
    print(json.dumps(dict(summary=[*times, cpu, *faults, *tails], batches=batches, trace=trace)))


def compare(out, round_id, compiler):
    detail = out.with_suffix(".jsonl")
    with tempfile.TemporaryDirectory() as tmp, out.open("w", newline="") as f, detail.open("w") as raw:
        writer = csv.writer(f)
        writer.writerow(("width,pair,side,sha256,load_ns,first_ns,close_ns,cycle_ns,cpu_ns,minflt,majflt,"
                         "first_p95,first_p99,close_p95,close_p99,cycle_p95,cycle_p99").split(","))
        for count in (128, 512):
            work = Path(tmp).resolve()
            if sys.platform == "darwin":
                path = image_path(Path("candidate").resolve(), count)
                if path.read_bytes() != image_path(Path("previous"), count).read_bytes():
                    raise ValueError("different macOS demand inputs")
            else:
                compile_image(compiler.resolve(), work, count)
                path = image_path(work, count)
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            for pair in range(6):
                order = ["previous", "candidate"]
                if (pair + round_id) % 2 == 0:
                    order.reverse()
                for side in order:
                    record = json.loads(subprocess.check_output(
                        [sys.executable, "-B", __file__, "--sample", side, str(path), str(count)],
                        text=True, timeout=60))
                    result = record["summary"]
                    batches = record["batches"]
                    if len(batches) != (2 if count == 512 else 1) or any(len(b) != 100 for b in batches):
                        raise ValueError("incomplete short-cycle sample")
                    trace = record["trace"]
                    expected = 100 if count == 512 and sys.platform != "win32" else 0
                    if len(trace) != expected:
                        raise ValueError("incomplete CPU trace")
                    raw.write(json.dumps(dict(width=count, pair=pair, side=side,
                                              sha256=digest, batches=batches, trace=trace)) + "\n")
                    if len(result) != 13:
                        raise ValueError(result)
                    writer.writerow([count, pair, side, digest, *result])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=Path("candidate/coffee2"))
    parser.add_argument("--sample", choices=["previous", "candidate"])
    parser.add_argument("path", type=Path)
    parser.add_argument("number", type=int)
    args = parser.parse_args()
    if args.sample:
        sample(args.sample, args.path, args.number)
    else:
        compare(args.path, args.number, args.compiler)
