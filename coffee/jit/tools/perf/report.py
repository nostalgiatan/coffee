"""Merge unpacked, digest-checked public Actions reports into portable CSV."""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics

from demand import CYCLE_SIZES, SCALES, summary as percentiles
import packing
from sparse import MATRIX
from source_owners import summarize as source_summary

DEV1 = "62bea9b0232b7f66817975ff95d998b8f27cfd1d"
DEV2 = "9b7a0b5fb26803946fed255b824eaa62f986ad14"


STABLE = "c817d1fac5b600de22b1cc42fcb0e20e8fe166be"
V0130 = "1a56dc479ace25c75a82f42ac42d65ea8a6faad1"
CHECKED = (DEV1, DEV2, V0130, STABLE)


def rows(path):
    with path.open(newline="", encoding="utf-8-sig") as file:
        return list(csv.DictReader(file))


def write(path, data):
    with path.open("w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, fieldnames=list(dict.fromkeys(k for d in data for k in d)))
        writer.writeheader()
        writer.writerows(data)


def scope_matrix(path, *, groups=False):
    values = rows(path)
    if groups:
        key_field, sizes, first = "rows", (1, 8, 64, 512, 4096), "native"
    else:
        key_field, sizes, first = "arity", (0, 1, 4, 8), "named"
    expected = {(str(n), p) for n in sizes for p in (first, "bound", "scope", "batch")}
    result = {}
    for row in values:
        key = row[key_field], row["path"]
        if key not in expected or key in result:
            raise ValueError(f"{path} unexpected scope row {key}")
        if row["samples"] != "100" or row["calls_per_sample"] != "4096":
            raise ValueError(f"{path} incomplete scope samples")
        ns = [float(row["ns_" + q]) for q in ("p50", "p95", "p99")]
        if not all(math.isfinite(x) and x > 0 for x in ns) or ns != sorted(ns):
            raise ValueError(f"{path} invalid scope distribution")
        result[key] = dict(zip(("p50", "p95", "p99"), ns))
    if set(result) != expected:
        raise ValueError(f"{path} incomplete scope matrix")
    return values, result


def native_targets(root):
    # Keep old archives readable without pairing different OS generations.
    arm = {prefix for prefix in ("runtime-macos-15", "runtime-macos-26")
           if any((root / f"{prefix}-{n}").is_dir() for n in (1, 2))}
    if len(arm) != 1:
        raise ValueError("expected results from exactly one macOS ARM runner image")
    return {"runtime": "linux-x86_64", "windows-runtime": "windows-x86_64",
            arm.pop(): "macos-aarch64", "runtime-macos-15-intel": "macos-x86_64"}


def source_matrix(root, baseline, candidate):
    targets = native_targets(root)
    targets["runtime-arm64"] = "linux-aarch64"
    records = []
    for prefix, platform in targets.items():
        for number in (1, 2):
            folder = root / f"{prefix}-{number}"
            for side, rev in (("previous", baseline), ("candidate", candidate)):
                if (folder / f"{side}.rev").read_text(encoding="utf-8-sig").strip() != rev:
                    raise ValueError(f"{folder} {side} revision mismatch")
            order = ["previous", "candidate"] if number == 1 else ["candidate", "previous"]
            if (folder / "demand-order.txt").read_text(encoding="utf-8-sig").splitlines()[:2] != order:
                raise ValueError(f"{folder} unexpected demand order")
            samples = json.loads((folder / "source-owners.json").read_bytes())
            for row in source_summary(samples):
                records.append(dict(platform=platform, round=number, candidate=candidate, **row))
    return records


def summary(root, out, baseline, candidate, *, source=False):
    if source:
        records = source_matrix(root, baseline, candidate)
        out.mkdir(parents=True, exist_ok=True)
        write(out / "source-owners-ns.csv", records)
        return
    targets = native_targets(root)
    measurements, resources, sparse, scopes = [], [], [], []
    traversals = []
    histories, periodic = [], []
    matrix = {10: [1, 5, 10], 100: [1, 10, 100]}
    for count in (1000, 10000, 100000):
        matrix[count] = [1, 10, 100, count]
    legacy = [(n, c) for n, seq in matrix.items() for c in seq]
    sparse_cases = [(n, c) for n, seq in MATRIX.items() for c in seq]
    cycle_shapes = {str(size) for size in CYCLE_SIZES} | {"callback-7"}
    for prefix, target in targets.items():
        for number in (1, 2):
            folder = root / f"{prefix}-{number}"
            meta = dict(platform=target, round=number, baseline=baseline, candidate=candidate)
            sides = [json.loads((folder / f"{side}-demand.json").read_text())
                     for side in ("previous", "candidate")]
            cycles = any("cycles" in d for d in sides)
            cases = sparse_cases if cycles else legacy
            if baseline in CHECKED and (baseline in (DEV2, V0130, STABLE) or any("packing" in d for d in sides)):
                expected = ["previous", "candidate"] if number == 1 else ["candidate", "previous"]
                if (folder / "demand-order.txt").read_text().splitlines()[:2] != expected:
                    raise ValueError(f"{folder} unexpected demand order")
                if not all("packing" in d for d in sides):
                    raise ValueError(f"{folder} missing traversal results")
            images = {}

            def compare_image(key, record):
                if baseline in CHECKED:
                    ident = (record["sha256"], int(record["image_bytes"]))
                    if images.setdefault(key, ident) != ident:
                        raise ValueError(f"{folder} mismatched image for {key}")

            for d in sides:
                for group in ("sizes", "cycles"):
                    for size, item in d.get(group, {}).items():
                        compare_image(size, item)
            if baseline in CHECKED and sides[0]["sizes"].keys() != sides[1]["sizes"].keys():
                raise ValueError(f"{folder} mismatched demand sizes")
            for side, rev in [("previous", baseline), ("candidate", candidate)]:
                if (folder / f"{side}.rev").read_text(encoding="utf-8-sig").strip() != rev:
                    raise ValueError(f"{folder} {side} revision mismatch")
                cells = rows(folder / f"{side}-sparse.csv")
                if [(int(d["functions"]), int(d["calls"])) for d in cells] != cases:
                    raise ValueError(f"{folder} {side} incomplete sparse matrix")
                for d in cells:
                    compare_image(d["functions"], d)
                    if side == "candidate" or "decoded" in d:
                        if (any(d[k] != d["calls"] for k in ("decoded", "generated", "demands"))
                                or d["total"] != d["functions"] or int(d["speculative"]) or int(d["hot"])
                                or not 0 < int(d["executable_bytes"]) <= int(d["mapped_bytes"])
                                or int(d["background_cpu_ns"]) not in (-1, 0)):
                            raise ValueError(f"{folder} invalid work counters: {d}")
                    sparse.append(dict(**meta, side=side, **d))
            sample, current_scope = scope_matrix(folder / "candidate-scope.csv")
            for d in sample:
                scopes.append(dict(platform=target, round=number, candidate=candidate, **d))
            pairs = "summary.csv" if prefix == "windows-runtime" else "previous-candidate.csv"
            for row in rows(folder / pairs):
                measurements.append(dict(**meta, suite="paired", **row))
            for label, report in zip(("previous", "candidate"), sides):
                for probe, patterns, output in (("history", (1, -1, 3), histories),
                                                ("periodic", packing.PERIODS, periodic)):
                    if not any(probe in data for data in sides):
                        continue
                    expected = {(step, trial) for step in patterns for trial in range(10)}
                    for row in report.get(probe, []):
                        key = row["step"], row["trial"]
                        if key not in expected:
                            raise ValueError(f"{folder} unexpected {probe} row {key}")
                        expected.remove(key)
                        if row["speculative"] != 4 or not 0 <= row["hits"] <= 4 or row["next_four_ns"] <= 0:
                            raise ValueError(f"{folder} invalid {probe} measurement")
                        output.append(dict(**meta, side=label, **row))
                    if expected:
                        raise ValueError(f"{folder} incomplete {probe} probe")
                for sample in report.get("closed_owners", []):
                    resources.append(dict(**meta, side=label, **sample))
                if "packing" in report:
                    expected = {(i, order, n) for i, order in enumerate(packing.ORDERS)
                                for n in (1, packing.READERS)}
                    for row in report["packing"]:
                        packing.validate(row)
                        if row["demands"] != packing.WIDTH:
                            raise ValueError(f"{folder} incomplete cold traversal")
                        expected.remove((row["trial"], row["order"], row["readers"]))
                        traversals.append(dict(**meta, side=label, **row))
                    if expected:
                        raise ValueError(f"{folder} missing cold traversals: {expected}")

            def record(suite, metric, a, b, n):
                row = dict(**meta, suite=suite, metric=metric, n=n)
                for q in ("50", "95", "99"):
                    v = a.get("p" + q)
                    w = b["p" + q]
                    row.update({"a" + q: v, "b" + q: w,
                                "delta" + q + "_pct": round(100 * (w / v - 1), 3) if v else None})
                measurements.append(row)

            # Older archives only sampled the candidate. Preserve their
            # single-sided scopes.csv without inventing a baseline.
            if (folder / "previous-scope.csv").exists():
                _, old_scope = scope_matrix(folder / "previous-scope.csv")
                for (arity, method), timing in current_scope.items():
                    record("ffi-" + arity, method, old_scope[arity, method], timing, 100)

            if baseline in (V0130, STABLE) or (folder / "candidate-groups.csv").exists():
                _, left = scope_matrix(folder / "previous-groups.csv", groups=True)
                _, right = scope_matrix(folder / "candidate-groups.csv", groups=True)
                for (width, method), timing in right.items():
                    record("group-" + width, method, left[width, method], timing, 100)

            if any("scales" in d for d in sides):
                for d in sides:
                    compare_image("scales", d["scales"])
                for factor in map(str, SCALES):
                    runs = [d["scales"]["samples_ns"][factor] for d in sides]
                    if any(len(t) != 100 for t in runs):
                        raise ValueError(f"{folder} incomplete column samples")
                    record("bound-column-65536", "factor-" + factor,
                           percentiles(runs[0]), percentiles(runs[1]), 100)
            if cycles:
                for d in sides:
                    if set(d.get("cycles", {})) != cycle_shapes:
                        raise ValueError(f"{folder} incomplete short-cycle matrix")
                for size in sorted(cycle_shapes):
                    keys = {"open", "load", "first", "open_to_first", "close", "cycle"}
                    if size == "callback-7":
                        keys.add("register")
                    before, after = [d["cycles"][size] for d in sides]
                    for group in (before, after):
                        if (len(group["samples_ns"]) != 100 or set(group["summary"]) != keys
                                or any(q["n"] != 100 for q in group["summary"].values())):
                            raise ValueError(f"{folder} incomplete short-cycle samples")
                    for key in sorted(keys):
                        record("cycle-" + size, key, before["summary"][key],
                               after["summary"][key], 100)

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
    write(out / "sparse.csv", sparse)
    write(out / "scopes.csv", scopes)
    if traversals:
        write(out / "packing.csv", traversals)
    if histories:
        write(out / "history.csv", histories)
    if periodic:
        if len(periodic) != 2 * 2 * len(targets) * 10 * len(packing.PERIODS):
            raise ValueError("incomplete periodic comparison")
        write(out / "periodic.csv", periodic)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("baseline")
    parser.add_argument("candidate")
    parser.add_argument("--source", action="store_true",
                        help="validate both rounds on all five hosts and summarize candidate source calls")
    summary(**vars(parser.parse_args()))
