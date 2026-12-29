"""Candidate-only trusted source measurements. v0.13.1 lacks this entry."""
from concurrent.futures import ThreadPoolExecutor
import argparse
import ctypes as ct
import csv
import json
from pathlib import Path
import threading
from time import perf_counter_ns as now, process_time_ns as cpu

from demand import I64, PTR, open_library, summary


def summarize(report):
    """Count a concurrent interval once for throughput, once per request for latency."""
    expected = {(width, owners) for width in (1, 32, 512) for owners in (1, 4)}
    result = []
    for case in report:
        width, owners = case["width"], case["owners"]
        if (width, owners) not in expected:
            raise ValueError("unknown or duplicate source configuration")
        expected.remove((width, owners))
        lanes = case["samples_by_lane"]
        if len(lanes) != owners or any(len(lane) != 128 // owners for lane in lanes):
            raise ValueError("incomplete owner lanes")
        phases = dict(load=[], first=[], request=[], batch_per_owner=[])
        previous_end = 0
        for group in zip(*lanes):
            for start, loaded, end in group:
                if not previous_end <= start < loaded < end:
                    raise ValueError("unordered source timestamps or overlapping batches")
                phases["load"].append(loaded - start)
                phases["first"].append(end - loaded)
                phases["request"].append(end - start)
            previous_end = max(row[2] for row in group)
            phases["batch_per_owner"].append((previous_end - min(row[0] for row in group)) / owners)
        for phase, values in phases.items():
            result.append(dict(width=width, owners=owners, phase=phase, **summary(values)))
    if expected:
        raise ValueError("incomplete source matrix")
    return result


def write_summary(path, rows):
    with path.with_suffix(".csv").open("w", encoding="utf-8", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def trace_requests(path, cases, reader):
    """Independent requests can overlap. Never treat one lane as another's child."""
    from phase_report import report
    trace = path.with_suffix(".cftrace")
    expected = {}
    with trace.open("w", encoding="ascii", newline="") as stream:
        for case in cases:
            root = f"source.{case['width']}.owners{case['owners']}"
            for lane in case["samples_by_lane"]:
                for start, loaded, end in lane:
                    for name, ns in (("load", loaded - start), ("first", end - loaded),
                                     (root, end - start)):
                        depth = int(name != root)
                        key = root + "/" + name if depth else root
                        expected.setdefault(key, []).append(ns)
                        stream.write(f"CFTRACE\t1\t{depth}\t{ns}\t{name}\n")
    result = report(reader, trace, path.with_suffix(".phases.json"))
    if result["roots"] != 6 * 128:
        raise ValueError("missing source requests")
    for row in result["rows"]:
        key = row["path"]
        times = sorted(expected.pop(key))
        total = sum(times)
        if (row["count"] != len(times) or row["inclusive_ns"] != total
                or row["self_ns"] != (total if "/" in key else 0)):
            raise ValueError(f"bad cfprof accounting for {key}")
        for q in (50, 95, 99):
            if row[f"p{q}_ns"] != times[(len(times) * q - 1) // 100]:
                raise ValueError(f"bad cfprof percentile for {key}")
    if expected:
        raise ValueError("missing source phases")


def measure(lib, owners, width):
    gate = threading.Barrier(owners, timeout=30)
    sources = ["".join(f"c def f{i}(x: int) -> int: return x * 7 + {i + lane}\n"
                       for i in range(width)).encode() for lane in range(owners)]
    entry = f"f{width - 1}".encode()

    def run(lane):
        src = sources[lane]
        err = ct.create_string_buffer(512)
        arg, result = I64(-3), I64()
        samples = []
        for iteration in range(-2, 128 // owners):
            h = lib.create()
            assert h > 0
            try:
                gate.wait()
                start = now()
                m = lib.cfjit_load_source(h, src, len(src), err, len(err))
                loaded = now()
                assert m > 0, err.value
                rc = lib.named(h, entry, ct.byref(arg), 1, ct.byref(result), err, len(err))
                end = now()
                assert rc == 0 and result.value == width - 22 + lane, err.value
            finally:
                assert lib.close(h) == 0
            if iteration >= 0:
                samples.append([start, loaded, end])
        return samples

    start_cpu = cpu()
    with ThreadPoolExecutor(max_workers=owners) as pool:
        rows = list(pool.map(run, range(owners)))
    return dict(owners=owners, width=width, process_cpu_ns_including_warmup=cpu() - start_cpu,
                samples_by_lane=rows)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("enable assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--reader", type=Path)
    args = parser.parse_args()
    path = args.output
    if path.suffix != ".json":
        parser.error("expected a .json output")
    lib = open_library(args.library.resolve(strict=True))
    lib.cfjit_load_source.argtypes = (I64, PTR, I64, PTR, I64)
    lib.cfjit_load_source.restype = I64
    report = [measure(lib, owners, width) for width in (1, 32, 512) for owners in (1, 4)]
    rows = summarize(report)
    path.write_text(json.dumps(report), encoding="utf-8")
    write_summary(path, rows)
    if args.reader:
        trace_requests(path, report, args.reader.resolve(strict=True))
