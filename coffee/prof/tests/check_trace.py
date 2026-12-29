"""Check the offline trace CLI, with optional real compiler output."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def record(depth, ns, phase):
    return f"CFTRACE\t1\t{depth}\t{ns}\t{phase}\n".encode()


def main(binary, *real_logs):
    def run(*args, status=0):
        proc = subprocess.run([binary, "--trace", *args], capture_output=True, timeout=30)
        assert proc.returncode == status, (args, proc.returncode, proc.stderr)
        if status:
            assert not proc.stdout and proc.stderr, proc
        return proc.stdout

    def report(path):
        data = json.loads(run(path, "--json"))
        assert data["schema"] == 1 and data["roots"] > 0
        rows = {row["path"]: row for row in data["rows"]}
        assert len(rows) == len(data["rows"])
        assert sum(r["count"] for p, r in rows.items() if "/" not in p) == data["roots"]
        children = dict.fromkeys(rows, 0)
        for path, row in rows.items():
            assert row["count"] > 0 and row["self_ns"] >= 0
            assert 0 <= row["p50_ns"] <= row["p95_ns"] <= row["p99_ns"] <= row["inclusive_ns"]
            if "/" in path:
                children[path.rsplit("/", 1)[0]] += row["inclusive_ns"]
        for path, row in rows.items():
            assert row["self_ns"] + children[path] == row["inclusive_ns"]
        return rows

    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "compiler log.txt"
        run(status=2)
        run(path, status=2)
        run(path, "--json", "extra", status=2)
        snapshot = b"CFJIT\t1\towner.load\t10\t0\t0\t4096\t-1\t0\t0\t0\t10\t0\t0\t0\n"
        path.write_bytes(snapshot + snapshot.replace(b"\n", b"\r\n"))
        first, second = json.loads(run(path, "--jit-json"))["snapshots"]
        assert first == second and first["background_cpu_ns"] == -1 and first["groups"] == 10
        for bad in (b"", snapshot[:-1], snapshot.replace(b"-1", b"-2"), snapshot + b"x",
                    snapshot.replace(b"owner.load", b"bad/name"), snapshot.replace(b"4096", b"9223372036854775808"),
                    snapshot.replace(b"10\t0\t0\t0\n", b"10\t11\t0\t0\n")):
            path.write_bytes(bad)
            run(path, "--jit-json", status=2)
        good = record(0, 10, "build")
        child = record(1, 6, "step")
        maximum = record(0, 2**63 - 1, "build")
        for invalid in (b"", b"unrelated\n", b"CFTRACE\n", good[:-1], good + child,
                        record(2, 1, "gap") + good, child * 2 + good + good,
                        good.replace(b"\t1\t", b"\t2\t"), maximum + good,
                        record(0, 2**63, "x"), record(0, -1, "x"), record(-1, 0, "x"),
                        record(0, "", "x"), record(0, "1x", "x"), record(0, 0, ""),
                        record(0, 1, "a/b"), record(0, 0, "a\tb"), record(0, 0, "a\0b")):
            path.write_bytes(invalid)
            run(path, "--json", status=2)
        # Two occurrences of the same parent, one with repeated siblings.
        # Percentiles must use each occurrence, not differences of quantiles.
        path.write_bytes(child + record(1, 2, "step") + good +
                         record(1, 1, "step") + record(0, 9, "build"))
        exclusive = json.loads(run(path, "--self-json"))
        assert exclusive["percentile_basis"] == "self_ns"
        by_path = {row["path"]: row for row in exclusive["rows"]}
        assert by_path["build"]["p50_ns"] == 2 and by_path["build"]["p99_ns"] == 8
        assert by_path["build/step"]["p50_ns"] == 2
        assert report(path)["build"]["p50_ns"] == 9
        path.write_bytes(maximum)
        assert report(path)["build"]["self_ns"] == 2**63 - 1
        path.write_bytes(b"warning\n" + (record(2, 2, "parse") + child +
                         record(1, 4, "parse") + good).replace(b"\n", b"\r\n")
                         + record(1, 0, "parse") + record(0, 8, "jit") + b"other text")
        rows = report(path)
        assert rows["build"]["self_ns"] == 0
        assert rows["build/step"]["self_ns"] == 4
        assert rows["build/step/parse"]["self_ns"] == 2
        assert rows["build/parse"]["self_ns"] == 4
        assert rows["jit/parse"]["inclusive_ns"] == 0
        assert b"build/step\t1\t4\t6\t6\t6\t6\n" in run(path)
        # Equal phase names at different depths and repeated siblings.
        path.write_bytes(b"".join(record(1, i, "unit") for i in range(20000, 0, -1))
                         + record(0, 200010000, "unit"))
        rows = report(path)
        assert rows["unit/unit"] == dict(path="unit/unit", count=20000, self_ns=200010000,
                                         inclusive_ns=200010000, p50_ns=10000, p95_ns=19000,
                                         p99_ns=19800)
        # Exercise hash collisions and grouping across multiple roots.
        path.write_bytes(b"".join(record(0, i, f"pass-{i % 1024}") for i in range(4096)))
        rows = report(path)
        assert len(rows) == 1024
        for i in range(1024):
            assert rows[f"pass-{i}"]["self_ns"] == 4 * i + 6144
    for path in real_logs:
        print(f"{path}: {len(report(path))} phase paths")
    print("cfprof trace checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions must be enabled")
    main(Path(sys.argv[1]).resolve(), *sys.argv[2:])
