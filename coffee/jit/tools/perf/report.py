"""Merge unpacked, digest-checked public Actions reports into portable CSV."""
import argparse
import csv
import json
from pathlib import Path
import statistics


def rows(path):
    with path.open(newline="", encoding="utf-8-sig") as file:
        return list(csv.DictReader(file))


def write(path, data):
    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=list(dict.fromkeys(k for d in data for k in d)))
        writer.writeheader()
        writer.writerows(data)


def summary(root, out, baseline, candidate):
    targets = {"runtime": "linux-x86_64", "windows-runtime": "windows-x86_64",
               "runtime-macos-15": "macos-aarch64", "runtime-macos-15-intel": "macos-x86_64"}
    measurements, resources = [], []
    for prefix, target in targets.items():
        for number in (1, 2):
            folder = root / f"{prefix}-{number}"
            meta = dict(platform=target, round=number, baseline=baseline, candidate=candidate)
            for side, rev in [("previous", baseline), ("candidate", candidate)]:
                if (folder / f"{side}.rev").read_text(encoding="utf-8-sig").strip() != rev:
                    raise ValueError(f"{folder} {side} revision mismatch")
            pairs = "summary.csv" if prefix == "windows-runtime" else "previous-candidate.csv"
            for row in rows(folder / pairs):
                measurements.append(dict(**meta, suite="paired", **row))
            sides = [json.loads((folder / f"{side}-demand.json").read_text())
                     for side in ("previous", "candidate")]
            for label, report in zip(("previous", "candidate"), sides):
                for sample in report.get("closed_owners", []):
                    resources.append(dict(**meta, side=label, **sample))

            def record(suite, metric, a, b, n):
                row = dict(**meta, suite=suite, metric=metric, n=n)
                for q in ("50", "95", "99"):
                    v = a.get("p" + q)
                    w = b["p" + q]
                    row.update({"a" + q: v, "b" + q: w,
                                "delta" + q + "_pct": round(100 * (w / v - 1), 3) if v else None})
                measurements.append(row)

            a, b = [d["sizes"] for d in sides]
            for size, group in b.items():
                for key, values in group["summary"].items():
                    old = a[size]["summary"].get(key, {})
                    if values["n"] != 100 or (old and old["n"] != 100):
                        raise ValueError("incomplete sample count")
                    record("exports-" + size, key, old, values, 100)
            if prefix == "runtime":
                def concurrent(side):
                    return {(r["arity"], r["readers"], r["mode"], r["path"]): r
                            for r in rows(folder / f"{side}-contention.csv")}
                old = concurrent("previous")
                for (arity, readers, mode, kind), current in concurrent("candidate").items():
                    prev = old[(arity, readers, mode, "named")]
                    for clock in ("wall_ns_", "cpu_ns_"):
                        def quantiles(row):
                            return {q: float(row[clock + q]) for q in ("p50", "p95", "p99")}
                        record(f"arity-{arity}-readers-{readers}-{mode}", clock + "named_to_" + kind,
                               quantiles(prev), quantiles(current), current["samples"])
                for side in ("previous", "candidate"):
                    for probe in ("rust", "dynamic", "kernels"):
                        traces = list(folder.glob(f"previous-candidate-*-{side}-{probe}.time"))
                        data = [[float(v) for v in t.read_text().split()] for t in traces]
                        if len(data) != 10:
                            raise ValueError("incomplete resource traces")
                        resources.append(dict(**meta, side=side, probe=probe,
                                              cpu_s_median=statistics.median(x + y for x, y, _ in data),
                                              max_rss_kib=max(z for _, _, z in data)))
    out.mkdir(parents=True, exist_ok=True)
    write(out / "timings-ns.csv", measurements)
    write(out / "resources.csv", resources)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("baseline")
    parser.add_argument("candidate")
    summary(**vars(parser.parse_args()))
