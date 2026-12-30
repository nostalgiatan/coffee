"""Audit public native A/B ZIPs without extracting or executing their contents."""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path
import re
import zipfile

from demand import summary
from report import STABLE, write
from source_owners import summarize


TARGETS = ("runtime", "runtime-arm64", "windows-runtime",
           "runtime-macos-26", "runtime-macos-15-intel")
SIDES = ("previous", "candidate")


def order(round_number):
    return [(i, side) for i in range(6)
            for side in (SIDES if (i + round_number) % 2 else SIDES[::-1])]


def compare(run, metric, pairs):
    result = dict(run=run, metric=metric)
    for side in SIDES:
        values = [v for (_, label), group in pairs.items() if label == side for v in group]
        if not all(math.isfinite(v) and v > 0 for v in values):
            raise ValueError(f"{run} invalid {metric} duration")
        for key, value in summary(values).items():
            result[f"{side}_{key}"] = value
    for q in ("p50", "p95", "p99"):
        result[f"change_{q}_pct"] = round(100 * (
            result["candidate_" + q] / result["previous_" + q] - 1), 3)
    return result


def calls(rows, number):
    pairs = {}
    digest = None
    for row in rows:
        if row["path"] != "bound":
            continue
        key = int(row["pair"]), row["side"]
        group = pairs.setdefault(key, [])
        if digest is None:
            digest = row["sha256"]
        if (digest != row["sha256"] or not re.fullmatch("[0-9a-f]{64}", digest)
                or int(row["calls"]) != 4096 or int(row["sample"]) != len(group)):
            raise ValueError("inconsistent bound call batch")
        group.append(float(row["wall_ns"]) / 4096)
    if list(pairs) != order(number) or any(len(v) != 100 for v in pairs.values()):
        raise ValueError("incomplete or reordered bound call pairs")
    return pairs


def audit(path, baseline, candidate):
    run = path.stem
    host, suffix = run.rsplit("-", 1)
    number = int(suffix)
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if len(set(names)) != len(names):
            raise ValueError(f"{run} duplicate ZIP member")
        for side, rev in zip(SIDES, (baseline, candidate)):
            if z.read(side + ".rev").decode("utf-8-sig").strip() != rev:
                raise ValueError(f"{run} wrong {side} revision")
        if host == "windows-runtime":
            z.getinfo("summary.csv")
        else:
            system = z.read("environment.txt").decode().splitlines()[0].split()
            os = "Darwin" if "macos" in host else "Linux"
            cpu = {"runtime-arm64": "aarch64", "runtime-macos-26": "arm64"}.get(host, "x86_64")
            if system[0] != os or cpu not in system:
                raise ValueError(f"{run} wrong native host")
        if z.read("demand-order.txt").decode("utf-8-sig").splitlines()[:2] != [
                side for _, side in order(number)[:2]]:
            raise ValueError(f"{run} wrong demand order")
        source = [dict(run=run, **row) for row in summarize(json.loads(z.read("source-owners.json")))]
        timing = []
        churn = [json.loads(line) for line in z.read("churn.jsonl").splitlines()]
        if len(churn) != 24:
            raise ValueError(f"{run} incomplete churn")
        for width in (128, 512):
            rows = [row for row in churn if row["width"] == width]
            keys = [(row["pair"], row["side"]) for row in rows]
            digest = json.loads(z.read(f"reuse-{width}.json"))["sha256"]
            if (keys != order(number) or not re.fullmatch("[0-9a-f]{64}", digest)
                    or any(row["sha256"] != digest for row in rows)):
                raise ValueError(f"{run} mismatched churn pair or image")
            samples = {key: [x for batch in row["batches"] for x in batch]
                       for key, row in zip(keys, rows)}
            if any(len(v) != (100 if width == 128 else 200) for v in samples.values()):
                raise ValueError(f"{run} incomplete churn pair")
            for phase in ("load", "first", "close", "cycle"):
                timing.append(compare(run, f"{width}-{phase}-ns",
                                      {k: [s[phase] for s in v] for k, v in samples.items()}))
        for name in ("callable", "callable-scaled", "callable-shifted"):
            rows = csv.DictReader(io.StringIO(z.read(name + ".csv").decode("utf-8-sig")))
            timing.append(compare(run, name + "-bound-batch-mean-ns", calls(rows, number)))
    return timing, source


def collect(root, out, baseline, candidate, partial=False):
    if baseline == candidate or not all(re.fullmatch("[0-9a-f]{40}", rev)
                                        for rev in (baseline, candidate)):
        raise ValueError("supply two distinct full revision IDs")
    expected = {f"{host}-{n}" for host in TARGETS for n in (1, 2)}
    files = {p.stem: p for p in root.glob("*.zip")}
    missing = sorted(expected - files.keys())
    if not files or files.keys() - expected or (missing and not partial):
        raise ValueError(f"missing {missing}, unexpected {sorted(files.keys() - expected)}")
    timing, source, manifest = [], [], []
    for run, path in sorted(files.items()):
        measurements, requests = audit(path, baseline, candidate)
        timing.extend(measurements)
        source.extend(requests)
        manifest.append(dict(run=run, baseline=baseline, candidate=candidate,
                             sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    out.mkdir(parents=True, exist_ok=False)
    write(out / "manifest.csv", manifest)
    write(out / "timings.csv", timing)
    write(out / "source.csv", source)
    status = dict(verified=len(files), missing=missing)
    (out / "coverage.json").write_text(json.dumps(status, indent=2) + "\n", encoding="utf-8")
    print(status)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("candidate")
    parser.add_argument("--baseline", default=STABLE)
    parser.add_argument("--partial", action="store_true", help="record missing jobs explicitly")
    collect(**vars(parser.parse_args()))
