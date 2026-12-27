"""Native macOS latency samples in ns and independent process resource snapshots."""
import csv
import json
import math
from pathlib import Path
from statistics import median
import subprocess
import sys
import time


def check(condition, message):
    if not condition:
        raise ValueError(message)


def run(*args):
    return subprocess.check_output(args, text=True, timeout=60)


def sample(side, target, pair):
    ns = {}
    resources = {}

    def record(key, value):
        # A single AOT call may finish within one tick on Apple Silicon.
        check(math.isfinite(value) and value >= 0, key)
        ns.setdefault(key, []).append(value)

    engines = ("clang", "aot", "jit")
    images = [("./cold-clang.dylib",), (side / "cold.dylib",),
              (side / "libcfjit.dylib", side / "cold.cflib")]
    for i in range(12):
        for j in range(3):
            k = (i + pair + j) % 3
            name = engines[k]
            lib, *module = images[k]
            # Use exactly the clock used by first.c, including across exec.
            launch = time.clock_gettime_ns(time.CLOCK_MONOTONIC)
            output = run("./first", lib, str(pair * 12 + i + 1), *module)
            entered, start, opened, resolved, ready, returned = map(int, output.split())
            check(launch <= entered <= start <= opened <= resolved <= ready <= returned, output)
            record(name + "_exec_to_main", entered - launch)
            record(name + "_cold_open", opened - start)
            record(name + "_cold_resolve", resolved - opened)
            if name == "jit":
                record("jit_cold_prepare", ready - resolved)
            record(name + "_first_ffi", returned - ready)
            record(name + "_open_to_result", returned - start)
            record(name + "_exec_to_result", returned - launch)

    for line in run(side / "kernels", side.resolve()).splitlines():
        key, value = line.split()
        record(key, float(value))
    for line in run(side / "lifecycle", side / f"first.{target}.cflib").splitlines():
        key, *fields = line.split()
        if key == "resources":
            stage, *values = fields
            keys = ["fd", "heap_bytes", "rss_bytes", "peak_rss_bytes", "user_us", "system_us"]
            check(len(values) == len(keys), line)
            resources[stage] = dict(zip(keys, map(int, values)))
        else:
            record(key, float(fields[0]))

    check(resources.keys() == {"start", "end"}, "missing resources")
    check(resources["start"]["fd"] == resources["end"]["fd"], "descriptor leak")
    expected = {"jit_cold_prepare": 12}
    for engine in engines:
        for op in ("exec_to_main", "cold_open", "cold_resolve", "first_ffi",
                   "open_to_result", "exec_to_result"):
            expected[f"{engine}_{op}"] = 12
        for op in ("mix", "filter", "branch", "filter_sorted", "branch_sorted"):
            expected[f"{engine}_{op}"] = 16
    for op in ("setup", "load", "first", "hot", "close"):
        expected["callback_" + op] = 128
    check({k: len(v) for k, v in ns.items()} == expected, "missing metrics")
    return dict(pair=pair, side=side.name, ns=ns, resources=resources)


def stats(values):
    v = sorted(values)
    return [median(v), v[math.ceil(.95 * len(v)) - 1], v[math.ceil(.99 * len(v)) - 1]]


def compare(out, target, reverse):
    sides = ("previous", "candidate")
    runs = []
    for i in range(10):
        for side in sides[::-1] if (i + reverse) % 2 else sides:
            print("pair", i + 1, side, flush=True)
            runs.append(sample(Path(side), target, i))
    (out / "previous-candidate.json").write_text(json.dumps(runs) + "\n")
    with (out / "previous-candidate.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["metric", "n", "a50", "a95", "a99", "b50", "b95", "b99",
                         "delta50_pct", "delta95_pct", "delta99_pct", "pairs_faster"])
        for key in sorted(runs[0]["ns"]):
            a, b = [[r["ns"][key] for r in runs if r["side"] == side] for side in sides]
            old, new = [stats(v for batch in group for v in batch) for group in (a, b)]
            change = [round(100 * (y / x - 1), 2) if x else None for x, y in zip(old, new)]
            wins = sum(median(y) < median(x) for x, y in zip(a, b))
            writer.writerow([key, sum(map(len, a)), *old, *new, *change, wins])
            print(f"{key:24} {old[0]:10.1f} -> {new[0]:10.1f} ns ({wins}/10)")


if __name__ == "__main__":
    compare(Path(sys.argv[1]), sys.argv[2], int(sys.argv[3]) - 1)
