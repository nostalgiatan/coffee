"""Linux measurements for Coffee's own modules. Run through run.sh."""
import csv
import io
import json
import math
import os
from pathlib import Path
import select
import statistics
import subprocess
import sys
from time import monotonic_ns, perf_counter_ns as clock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "bindings/python"))
from cfjit_client import CfjitClient


def check(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def wait_exit(proc, timeout):
    # Popen.wait(timeout) uses a polling backoff on older Python.
    pid = os.pidfd_open(proc.pid)
    try:
        check(select.select([pid], [], [], timeout)[0], "process exit timeout")
        check(proc.wait() == 0, f"{proc.args[0]} exited with {proc.returncode}")
    finally:
        os.close(pid)


def host(binary, record):
    image = (binary.parent / "sample.cflib").read_bytes()
    start = clock()
    with subprocess.Popen([binary, "--tcp", "127.0.0.1:0"], stdout=subprocess.PIPE,
                          text=True) as proc:
        try:
            check(select.select([proc.stdout], [], [], 10)[0], "host startup timeout")
            line = proc.stdout.readline().strip()
            check(line.startswith("listening tcp:127.0.0.1:"), line)
            addr = ("127.0.0.1", int(line.rsplit(":", 1)[1]))
            with CfjitClient(tcp=addr) as client:
                check(client.ping(), "first ping failed")
                record("host_to_ping", clock() - start)
                before_load = clock()
                module = client.load(image)
                ready = clock()
                check(client.call_i64("two", 20, 22) == 42, "first RPC result")
                returned = clock()
                record("tcp_load", ready - before_load)
                record("tcp_first_call", returned - ready)
                record("host_to_result", returned - start)
                for _ in range(12):
                    start = clock()
                    with CfjitClient(tcp=addr) as peer:
                        check(peer.ping(), "new ping failed")
                        record("tcp_new_ping", clock() - start)
                loop = clock()
                for _ in range(128):
                    start = clock()
                    check(client.ping(), "ping failed")
                    record("tcp_ping", clock() - start)
                record("tcp_stream_per_request", (clock() - loop) / 128)
                for i in range(64):
                    start = clock()
                    check(client.call_i64("two", i, 3) == i + 3, "RPC result")
                    record("tcp_call", clock() - start)
                client.unload(module)
                start = clock()
                check(client.shutdown(), "shutdown failed")
            wait_exit(proc, 5)
            record("host_shutdown", clock() - start)
        finally:
            if proc.poll() is None:
                proc.kill()


def capture(cmd, log):
    return subprocess.run(["/usr/bin/time", "-f", "%U %S %M", "-o", log, *cmd],
                          check=True, text=True, stdout=subprocess.PIPE, timeout=90).stdout


def cold_starts(side, record, pair):
    # Clock starts before creating a new C host. The child returns its
    # timestamps after checking the result and tearing down the library.
    targets = [("clang", ["./cold-clang.so"]), ("aot", [side / "cold.so"]),
               ("jit", [side / "libcfjit.so", side / "cold.cflib"])]
    for i in range(12):
        first = (pair + i) % 3
        for label, files in targets[first:] + targets[:first]:
            cmd = ["./first", files[0], str(pair * 12 + i + 1), *files[1:]]
            launch = monotonic_ns()
            output = subprocess.check_output(cmd, text=True, timeout=10)
            entered, start, opened, resolved, ready, returned = map(int, output.split())
            check(launch < entered <= start < opened <= resolved <= ready < returned,
                  "invalid startup timestamps")
            record(label + "_exec_to_main", entered - launch)
            record(label + "_cold_open", opened - start)
            record(label + "_cold_resolve", resolved - opened)
            if label == "jit":
                record("jit_cold_prepare", ready - resolved)
            record(label + "_first_ffi", returned - ready)
            record(label + "_open_to_result", returned - start)
            record(label + "_exec_to_result", returned - launch)


def sample(side, log, source, pair):
    data = {}

    def record(key, ns):
        check(math.isfinite(ns) and ns > 0, key)
        data.setdefault(key, []).append(ns)

    for _ in range(8):
        start = clock()
        with subprocess.Popen([side / "coffee2", source, "-j", "1", "--verify",
                               "--emit-lib=runtime", "-o", "compiled.cflib"]) as proc:
            try:
                wait_exit(proc, 30)
            finally:
                if proc.poll() is None:
                    proc.kill()
        record("compile_sample", clock() - start)
        check(Path("compiled.cflib").stat().st_size > 0, "empty module")
    obj = side / "branches.o"
    for _ in range(4):
        obj.unlink(missing_ok=True)
        start = clock()
        with subprocess.Popen([side / "coffee2", "branches.cf", "-j", "1", "-O1",
                               "--verify", "--emit-obj", "-o", obj]) as proc:
            try:
                wait_exit(proc, 30)
            finally:
                if proc.poll() is None:
                    proc.kill()
        record("compile_branches", clock() - start)
        check(obj.stat().st_size > 0, "empty object")
    rows = capture(["./lifecycle", "-r", "32", "-n", "16384", side / "libcfjit.so",
                    side / "sample.cflib", "two", "42", "20", "22"], str(log) + "-dynamic.time")
    for row in csv.DictReader(io.StringIO(rows)):
        for name, value in row.items():
            if name not in ("library", "round", "hot_calls"):
                record(name, float(value))
        record("dynamic_to_first", sum(float(row[k]) for k in (
            "dlopen_ns", "dlsym_ns", "owner_new_ns", "load_ns", "first_ns")))
        record("dynamic_teardown", int(row["close_ns"]) + int(row["dlclose_ns"]))
        record("dynamic_cycle", data["dynamic_to_first"][-1] + data["dynamic_teardown"][-1])
    result = capture([side / "perf", side / "cfjit"], str(log) + "-rust.time")
    for line in result.splitlines():
        name, ns = line.split()
        record(name, float(ns))
    host(side / "cfjit-host", record)
    cold_starts(side, record, pair)
    kernels = capture([side / "kernels", side.resolve(), "--standalone"], str(log) + "-kernels.time")
    for line in kernels.splitlines():
        name, ns = line.split()
        record(name, float(ns))
    for label in ("clang", "aot", "jit"):
        check(len(data[label + "_exec_to_result"]) == 12, "missing first-call samples")
        for task in ("mix", "filter", "branch", "filter_sorted", "branch_sorted"):
            check(len(data[f"{label}_{task}"]) == 16, "missing kernel samples")
    for profile in ("portable", "runtime"):
        for op in ("load", "first", "close"):
            check(len(data[f"profile_{profile}_{op}"]) == 16, "missing CFL2 samples")
    for name, n in [("hot_ns_per_call", 32), ("rust_map_64k", 32), ("worker", 16),
                    ("jit_single_branch", 16), ("jit_single_branch_sorted", 16),
                    ("sandbox", 16), ("callback_cycle", 32), ("tcp_ping", 128),
                    ("wide_load", 12), ("wide_close", 12), ("wide_load_close", 12),
                    ("rust_callback_hot", 32), ("host_to_result", 1),
                    ("rust_first_callback", 32), ("payload_load", 12)]:
        check(len(data[name]) == n, f"incomplete {name}")
    return data


def stats(values):
    v = sorted(values)
    return [statistics.median(v)] + [v[math.ceil(len(v) * q / 100) - 1] for q in (95, 99)]


def compare(a, b, out, reverse, source):
    runs = []
    for pair in range(10):
        order = [a, b] if (pair + reverse) % 2 == 0 else [b, a]
        for label in order:
            print(f"{a} vs {b} pair {pair + 1} {label}", flush=True)
            log = out / f"{a}-{b}-{pair}-{label}"
            raw = sample(Path(label), log, source, pair)
            runs.append(dict(pair=pair, side=label, ns=raw))
    (out / f"{a}-{b}.json").write_text(json.dumps(runs) + "\n")
    keys = runs[0]["ns"].keys()
    check(all(r["ns"].keys() == keys for r in runs), "inconsistent metrics")
    with (out / f"{a}-{b}.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["metric", "n", "a50", "a95", "a99", "b50", "b95", "b99",
                         "delta50_pct", "delta95_pct", "delta99_pct", "pairs_faster"])
        for k in sorted(keys):
            samples = [[r["ns"][k] for r in runs if r["side"] == s] for s in (a, b)]
            check(list(map(len, samples[0])) == list(map(len, samples[1])), k)
            old, new = [stats(x for batch in side for x in batch) for side in samples]
            delta = [round((y / x - 1) * 100, 2) for x, y in zip(old, new)]
            wins = sum(statistics.median(y) < statistics.median(x)
                       for x, y in zip(*samples))
            writer.writerow([k, sum(map(len, samples[0])), *old, *new, *delta, wins])
            print(f"{k:24} {old[0]:10.1f} -> {new[0]:10.1f} ns ({delta[0]:+.2f}%) {wins}/10")


if __name__ == "__main__":
    output = Path(sys.argv[1])
    reverse = int(sys.argv[2]) - 1
    fixture = sys.argv[3]
    check(len(os.sched_getaffinity(0)) == 1, "pin one logical CPU")
    for side in sys.argv[4:]:
        result = capture(["./reload", side + "/libcfjit.so"], output / (side + ".time"))
        check("512 cfjit reloads: heap before=" in result, "missing glibc heap counters")
        (output / (side + ".heap")).write_text(result)
    compare("previous", "candidate", output, reverse, fixture)
    if "series" in sys.argv[4:]:
        compare("series", "candidate", output, not reverse, fixture)
