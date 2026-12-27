"""Measure two trusted Win64 builds on one allowed logical processor."""
import csv
import ctypes
import json
import math
from pathlib import Path
import statistics
import subprocess
import sys

SIDES = ("previous", "candidate")
ENGINES = ("clang", "aot", "jit")
RESOURCES = ("handles_before", "handles_after", "peak_working_set_bytes",
             "private_bytes", "user_ms", "kernel_ms", "qpc_tick_ns")


def pin_cpu():
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    mask, system = ctypes.c_size_t(), ctypes.c_size_t()
    handle = ctypes.c_void_p(-1)  # Pseudo-handle for this process.
    if not kernel.GetProcessAffinityMask(handle, ctypes.byref(mask), ctypes.byref(system)):
        raise ctypes.WinError(ctypes.get_last_error())
    bit = mask.value & -mask.value
    if not kernel.SetProcessAffinityMask(handle, ctypes.c_size_t(bit)):
        raise ctypes.WinError(ctypes.get_last_error())
    return bit.bit_length() - 1


def cold_starts(directory, pair):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    freq, launch = ctypes.c_int64(), ctypes.c_int64()
    if not kernel.QueryPerformanceFrequency(ctypes.byref(freq)) or freq.value <= 0:
        raise ctypes.WinError(ctypes.get_last_error())
    tick_ns = 1e9 / freq.value
    counter = kernel.QueryPerformanceCounter
    targets = [("clang", r".\cold-clang.dll", []), ("aot", r".\cold.dll", []),
               ("jit", r".\cfjit.dll", ["profile-runtime.cflib"])]
    metrics = {}

    def record(name, ticks):
        metrics.setdefault(name, []).append(ticks * tick_ns)

    for i in range(12):
        first = (pair + i) % len(targets)
        for label, dll, extra in targets[first:] + targets[:first]:
            cmd = [directory / "first.exe", dll, str(pair * 12 + i + 1), *extra]
            if not counter(ctypes.byref(launch)):
                raise ctypes.WinError(ctypes.get_last_error())
            output = subprocess.check_output(cmd, cwd=directory, text=True, timeout=10)
            entered, start, opened, resolved, ready, returned = map(int, output.split())
            # A native call may finish during the same QPC tick.
            if not launch.value < entered <= start < opened <= resolved <= ready <= returned:
                raise ValueError(f"invalid {label} startup timestamps: {output}")
            record(label + "_exec_to_main", entered - launch.value)
            record(label + "_cold_open", opened - start)
            record(label + "_cold_resolve", resolved - opened)
            if label == "jit":
                record("jit_cold_prepare", ready - resolved)
            record(label + "_first_ffi", returned - ready)
            record(label + "_open_to_result", returned - start)
            record(label + "_exec_to_result", returned - launch.value)
    if len(metrics) != 19 or any(len(v) != 12 for v in metrics.values()):
        raise ValueError("incomplete startup metrics")
    return metrics


def sample(directory, pair):
    metrics = {}
    resources = {}
    for program in ("lifecycle.exe", "kernels.exe"):
        cmd = [directory / program]
        if program == "kernels.exe":
            cmd.append(".")
        text = subprocess.check_output(cmd, cwd=directory, text=True, timeout=90)
        for line in text.splitlines():
            name, *fields = line.split()
            if name == "resource":
                resources = dict(zip(RESOURCES, map(float, fields), strict=True))
                continue
            value, = map(float, fields)
            if not math.isfinite(value) or value < 0:
                raise ValueError(line)
            metrics.setdefault(name, []).append(value)
    keys = {"owner_new_ns", "load_ns", "close_ns", "dynamic_cycle", "dynamic_teardown"}
    for profile in ("portable", "runtime"):
        for op in ("load", "first", "close"):
            keys.add(f"profile_{profile}_{op}")
    for engine in ENGINES:
        for op in ("mix", "filter", "branch", "filter_sorted", "branch_sorted",
                   "reload_open", "reload_resolve", "reload_first_ffi", "reload_open_to_result",
                   "hot_call", "free_library"):
            keys.add(f"{engine}_{op}")
    if metrics.keys() != keys or any(len(v) != 16 for v in metrics.values()):
        raise ValueError(f"incomplete metrics: {keys ^ metrics.keys()}")
    if resources["handles_after"] != resources["handles_before"] or resources["qpc_tick_ns"] <= 0:
        raise ValueError(resources)
    metrics.update(cold_starts(directory, pair))
    return metrics, resources


def stats(values):
    v = sorted(values)
    return [statistics.median(v)] + [v[math.ceil(len(v) * p / 100) - 1] for p in (95, 99)]


def main(root, run):
    out = root / "reports"
    cpu = pin_cpu()
    runs = []
    for pair in range(10):
        for label in SIDES if (pair + run) % 2 else reversed(SIDES):
            values, resources = sample(root / label, pair)
            runs.append(dict(pair=pair, side=label, ns=values, resources=resources))
            print(f"round {run} pair {pair + 1}: {label}", flush=True)
    (out / "samples.json").write_text(json.dumps(dict(cpu=cpu, round=run, runs=runs)) + "\n")
    with (out / "summary.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["metric", "n", "a50", "a95", "a99", "b50", "b95", "b99",
                         "delta50_pct", "delta95_pct", "delta99_pct", "pairs_faster"])
        for key in sorted(runs[0]["ns"]):
            samples = [[x["ns"][key] for x in runs if x["side"] == side] for side in SIDES]
            a, b = [stats(v for batch in batches for v in batch) for batches in samples]
            # A single native call can fit entirely inside one QPC tick.
            changes = [round(100 * (y / x - 1), 2) if x else "" for x, y in zip(a, b)]
            wins = sum(statistics.median(y) < statistics.median(x)
                       for x, y in zip(*samples))
            writer.writerow([key, sum(map(len, samples[0])), *a, *b, *changes, wins])
            print(f"{key:25} {a[0]:10.2f} -> {b[0]:10.2f} ns  {wins}/10")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), int(sys.argv[2]))
