"""Validate an AArch64 pair without assuming identical library binaries."""
import csv
import json
from pathlib import Path
import sys

from demand import CYCLE_SIZES, summary
from report import scope_matrix

folder = Path(sys.argv[1])
order = ["previous", "candidate"]
if (folder / "demand-order.txt").read_text().splitlines() != order[::1 if sys.argv[2] == "1" else -1]:
    raise ValueError("unexpected order")
reports = []
for side in order:
    scope_matrix(folder / f"{side}-scope.csv")
    scope_matrix(folder / f"{side}-groups.csv", groups=True)
    reports.append(json.loads((folder / f"{side}-demand.json").read_bytes()))
    trace = reports[-1]["closed_owners"]
    if len(trace) != 9 or trace[0]["cycles"] or trace[-1]["cycles"] != 512:
        raise ValueError("missing lifecycle samples")
with (folder / "paired.csv").open("w", newline="") as output:
    writer = csv.writer(output)
    writer.writerow("suite size metric a50 a95 a99 b50 b95 b99".split())
    for suite in ("cycles", "sizes"):
        left, right = (r[suite] for r in reports)
        expected = set(map(str, CYCLE_SIZES)) | ({"callback-7"} if suite == "cycles" else {"2048"})
        if set(left) != expected or set(right) != expected:
            raise ValueError("missing function counts")
        for size, a in left.items():
            b = right[size]
            if any(a[k] != b[k] for k in ("sha256", "image_bytes")):
                raise ValueError(f"unmatched input {size}")
            for metric in sorted(a["summary"]):
                if metric not in b["summary"]:
                    raise ValueError(metric)
                row = [suite, size, metric]
                for sample in (a, b):
                    values = [x[metric] for x in sample["samples_ns"]]
                    if len(values) != 100:
                        raise ValueError(metric)
                    stats = summary(values)
                    row.extend(stats[k] for k in ("p50", "p95", "p99"))
                writer.writerow(row)
