"""Replay verified lifecycle timings in cfprof without instrumenting the A/B runs."""
import argparse
import collections
import json
from io import BytesIO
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


def verify_stages(binary, results):
    from jit_stages import FIELDS, WIDTHS
    records = []
    for side in ("previous", "candidate"):
        rows = json.loads((results / f"{side}-demand.json").read_text())["jit_stages"]
        expected = [f"{side}.{kind}.{width}.{stage}" for kind in ("pure", "mixed")
                    for width in WIDTHS if kind == "pure" or width != 1
                    for stage in ("load", "bind", "call", "replace")]
        if [row["phase"] for row in rows] != expected:
            raise ValueError("incomplete JIT stage coverage")
        records.extend(rows)
    trace = results / "work.cftrace"
    with trace.open("w", encoding="ascii", newline="\n") as stream:
        for row in records:
            print("CFJIT", 1, row["phase"], *(row[k] for k in FIELDS), sep="\t", file=stream)
    raw = subprocess.check_output([binary, "--trace", trace, "--jit-json"], timeout=60)
    if json.loads(raw) != {"schema": 1, "snapshots": records}:
        raise ValueError("JIT stage replay mismatch")
    (results / "work.json").write_bytes(raw)


def replay(binary, results):
    verify_stages(binary, results)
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
    # Check occurrence links and folded stacks independently of aggregate
    # JSON. These subprocesses run after all timed trials have finished.
    events = BytesIO(subprocess.check_output([binary, "--trace", trace, "--events"], timeout=120))
    phases = ("open", "load", "first", "close")
    index = 0
    for line in (results / "churn.jsonl").read_text().splitlines():
        record = json.loads(line)
        root = f"{record['side']}.{record['width']}"
        for batch in record["batches"]:
            for sample in batch:
                for offset, name in enumerate((*phases, root)):
                    child = offset < len(phases)
                    ns = sample[name if child else "cycle"]
                    if json.loads(events.readline()) != {
                        "id": index + offset, "parent": index + len(phases) if child else -1,
                        "name": name, "self_ns": ns if child else 0, "inclusive_ns": ns,
                    }:
                        raise ValueError(f"incorrect event at {index + offset}")
                index += len(phases) + 1
    if events.read():
        raise ValueError("unexpected extra lifecycle events")
    folded = subprocess.check_output([binary, "--trace", trace, "--folded"], timeout=120)
    stacks = {k.replace("/", ";"): sum(v) for k, v in expected.items() if "/" in k and sum(v)}
    for line in folded.decode("ascii").splitlines():
        path, value = line.split()
        if stacks.pop(path) != int(value):
            raise ValueError("incorrect exclusive time for " + path)
    if stacks:
        raise ValueError("missing stacks")
    (results / "lifecycle.folded").write_bytes(folded)
    exclusive = subprocess.check_output([binary, "--trace", trace, "--self-json"], timeout=120)
    independent = json.loads(exclusive)
    if independent["percentile_basis"] != "self_ns" or independent["roots"] != result["roots"]:
        raise ValueError("invalid exclusive timing metadata")
    (results / "lifecycle-self.json").write_bytes(exclusive)
    if len(independent["rows"]) != len(result["rows"]):
        raise ValueError("missing exclusive paths")
    for row, own in zip(result["rows"], independent["rows"]):
        path = row["path"]
        expected_self = dict(row)
        if "/" not in path:
            expected_self.update(p50_ns=0, p95_ns=0, p99_ns=0)
        if own != expected_self:
            raise ValueError("wrong self percentiles for " + path)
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
