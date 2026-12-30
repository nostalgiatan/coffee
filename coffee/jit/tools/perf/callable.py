"""Compare C and checked product calls in six alternating fresh-process pairs."""
import argparse
import csv
import hashlib
import math
from pathlib import Path
import subprocess
import sys


def compare(out, round_id, mode="--paired"):
    methods = ("native", "vector", "callable", "bound", "direct")
    if mode == "--float":
        methods = tuple(f"{path}-{n}" for path in ("checked", "scope", "batch") for n in range(5))
    if mode == "--wide":
        methods = tuple(f"{path}-{n}" for path in ("scope", "batch") for n in range(3, 9))
    binary = "scope.exe" if sys.platform == "win32" else "scope"
    sides = [Path("previous"), Path("candidate")]
    image = "scope_abi.cflib" if mode in ("--float", "--wide") else "contention.cflib"
    images = [(d / image).read_bytes() for d in sides]
    if images[0] != images[1]:
        raise ValueError("different callable inputs")
    digest = hashlib.sha256(images[0]).hexdigest()
    with out.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow("pair,side,sha256,sample,path,calls,wall_ns,cpu_ns".split(","))
        for pair in range(6):
            for d in (sides if (round_id + pair) % 2 else sides[::-1]):
                raw = subprocess.check_output(
                    [str((d / binary).resolve()), image, mode],
                    cwd=d, text=True, timeout=90)
                expected = {(sample, method) for sample in range(100) for method in methods}
                for row in csv.DictReader(raw.splitlines()):
                    wall = float(row["wall_ns"])
                    if not math.isfinite(wall) or wall <= 0 or int(row["calls"]) != 4096:
                        raise ValueError(row)
                    expected.remove((int(row["sample"]), row["path"]))
                    writer.writerow([pair, d.name, digest, row["sample"], row["path"],
                                     row["calls"], row["wall_ns"], int(row["cpu_ns"])])
                if expected:
                    raise ValueError("incomplete callable measurements")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("round", type=int, choices=(1, 2))
    args = parser.parse_args()
    compare(args.output, args.round)
    for kind in ("scaled", "shifted"):
        compare(args.output.with_name(f"callable-{kind}.csv"), args.round, f"--paired-{kind}")
    compare(args.output.with_name("callable-f64.csv"), args.round, "--float")
    compare(args.output.with_name("callable-wide.csv"), args.round, "--wide")
