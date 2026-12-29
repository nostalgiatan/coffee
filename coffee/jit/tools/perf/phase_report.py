"""Replay verified lifecycle timings in cfprof without instrumenting the A/B runs."""
import argparse
import collections
import json
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
COFFEE = HERE.parents[2]


def build(compiler, dest):
    src = COFFEE / "prof/src"
    command = [compiler, src / "trace_main.cf", "-I", src, "-I", COFFEE / "ir/src",
               "-I", COFFEE.parent / "library", "--verify", "--no-cc", "-j", "1",
               "--time=trace", "-o", dest]
    proc = subprocess.run(command, stdout=subprocess.PIPE, timeout=180)
    raw = proc.stdout
    if proc.returncode:
        raise RuntimeError(raw.decode("utf8", "replace"))
    if b"CFTRACE\t1\t" not in raw:
        raise ValueError("compiler did not emit timing records")
    dest.with_suffix(".cftrace").write_bytes(raw)


def report(binary, trace, dest):
    raw = subprocess.check_output([binary, "--trace", trace, "--json"], timeout=120)
    parsed = json.loads(raw)
    if parsed["schema"] != 1 or not parsed["rows"]:
        raise ValueError("missing phase summary")
    dest.write_bytes(raw)
    return parsed


def replay(binary, results):
    compiler_trace = binary.with_suffix(".cftrace")
    (results / "compiler.cftrace").write_bytes(compiler_trace.read_bytes())
    report(binary, compiler_trace, results / "compiler-phases.json")
    trace = results / "lifecycle.cftrace"
    expected = collections.defaultdict(list)
    with trace.open("w", encoding="ascii", newline="\n") as stream:
        for line in (results / "churn.jsonl").read_text().splitlines():
            record = json.loads(line)
            root = f"{record['side']}.{record['width']}"
            for batch in record["batches"]:
                for sample in batch:
                    for phase in ("open", "load", "first", "close"):
                        elapsed = sample[phase]
                        expected[root + "/" + phase].append(elapsed)
                        stream.write(f"CFTRACE\t1\t1\t{elapsed}\t{phase}\n")
                    total = sample["cycle"]
                    expected[root].append(total)
                    stream.write(f"CFTRACE\t1\t0\t{total}\t{root}\n")
    result = report(binary, trace, results / "lifecycle-phases.json")
    if result["roots"] != 3600:
        raise ValueError("incomplete short-cycle input")
    for row in result["rows"]:
        path = row["path"]
        samples = sorted(expected.pop(path))
        n = len(samples)
        if row["count"] != n or row["inclusive_ns"] != sum(samples):
            raise ValueError("wrong totals for " + path)
        if row["self_ns"] != (sum(samples) if "/" in path else 0):
            raise ValueError("wrong exclusive time for " + path)
        for p in (50, 95, 99):
            if row[f"p{p}_ns"] != samples[(n * p - 1) // 100]:
                raise ValueError(f"wrong P{p} for {path}")
    if expected:
        raise ValueError("missing phases")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("binary", type=Path)
    cli.add_argument("--compiler", type=Path)
    cli.add_argument("--reports", type=Path)
    args = cli.parse_args()
    if args.compiler:
        build(args.compiler.resolve(), args.binary.resolve())
    if args.reports:
        replay(args.binary.resolve(), args.reports.resolve())
