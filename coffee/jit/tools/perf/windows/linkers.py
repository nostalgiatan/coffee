"""Time the same single-coordinator Coffee program with three PE linkers."""
import argparse
import csv
import hashlib
import json
import math
import statistics
import subprocess
import sys
from pathlib import Path
from time import perf_counter_ns

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from demand import compile_image, image_path


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def measure(probe, dll, width, directory):
    lines = subprocess.check_output([probe, dll, str(width)], cwd=directory,
                                    text=True, timeout=120).splitlines()
    if len(lines) != 53 or not lines[0].startswith("clock,") or not lines[-1].startswith("unload,"):
        raise ValueError("incomplete native results")
    freq, load, lookup = map(int, lines[0].split(",")[1:])
    scale = 1e9 / freq
    yield -1, dict(dll=load*scale, lookup=lookup*scale, unload=int(lines[-1].split(",")[1])*scale)
    for i, line in enumerate(lines[1:-1]):
        seq, create, load, first, bind, total, close, hot = map(int, line.split(","))
        if seq != i or hot != 1024 or min(create, load, first, bind, total, close) < 0:
            raise ValueError("invalid native result")
        yield i, dict(create=create*scale, load=load*scale, first=first*scale,
                      ready=(create+load+first)*scale, bind=bind*scale,
                      bound=total*scale/hot, close=close*scale)


def bench(root, round_id, dlls, *, series='linkers'):
    reports = root / "reports"
    order = list(dlls)
    if round_id == 2:
        order.reverse()
    groups = {}
    with (reports / f"{series}.csv").open("w", newline="") as fp:
        writer = csv.writer(fp)
        writer.writerow(["width", "block", "position", "build", "sample", "metric", "ns"])
        for width in (1, 512):
            work = root / ("linkers-" + str(width))
            digest = reports / f"linkers-{width}.sha256"
            if series == "linkers":
                work.mkdir()
                compile_image(root / "drivers/previous.exe", work, width)
                image_path(work, width).rename(work / "image.cflib")
                digest.write_text(sha(work / "image.cflib"))
            elif digest.read_text() != sha(work / "image.cflib"):
                raise ValueError("runtime comparison needs the original verified image")
            # One complete rotation forward and one backward. Fresh process per DLL.
            for block in range(2 * len(order)):
                seq = order if block < len(order) else order[::-1]
                n = block % len(order)
                for pos, key in enumerate(seq[n:] + seq[:n]):
                    for sample, metrics in measure(root / "linkers.exe", dlls[key], width, work):
                        for metric, ns in metrics.items():
                            writer.writerow([width, block, pos, key, sample, metric, ns])
                            if sample > 0:  # process-level and first-ever calls stay in the raw CSV
                                groups.setdefault((width, key, metric), []).append(ns)
    with (reports / f"{series}-summary.csv").open("w", newline="") as fp:
        writer = csv.writer(fp)
        writer.writerow(["width", "build", "metric", "samples", "p50_ns", "p95_ns", "p99_ns"])
        for key, values in sorted(groups.items()):
            values.sort()
            writer.writerow([*key, len(values), statistics.median(values),
                             *[values[math.ceil(len(values)*p/100)-1] for p in (95, 99)]])


def check_imports(path, crt):
    # dumpbin prints a DLL heading followed by its imported symbol rows.
    current = None
    seen = {}
    imports = subprocess.check_output(["dumpbin.exe", "/nologo", "/imports", path])
    for line in imports.splitlines():
        fields = line.lower().split()
        if len(fields) == 1 and fields[0].endswith(b".dll"):
            current = fields[0]
        elif fields and fields[-1] in (b"malloc", b"calloc", b"free", b"memcpy"):
            if fields[-1] in seen:
                raise ValueError("duplicate CRT import")
            seen[fields[-1]] = current
    heap = b"msvcrt.dll" if crt == "msvcrt" else b"ucrtbase.dll"
    copy = b"ucrtbase.dll" if crt == "ucrtbase" else b"msvcrt.dll"
    if seen != {b"malloc": heap, b"calloc": heap, b"free": heap, b"memcpy": copy}:
        raise ValueError(f"unexpected {crt} linkage: {seen}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("round", type=int, choices=(1, 2))
    parser.add_argument("gcc", type=Path)
    args = parser.parse_args()
    root = args.root.resolve()
    compiler = root / "drivers/candidate.exe"
    metadata = {}
    dlls = {side: root / side / "cfjit.dll" for side in ("previous", "candidate")}
    for linker in ("msvc", "mingw", "coffee")[::1 if args.round == 1 else -1]:
        out = root / ("serial-" + linker)
        command = [sys.executable, "-B", HERE.parents[1] / "build-serial.py",
                   "--compiler", compiler, "--output", out, "--linker", linker]
        if linker == "mingw":
            command.extend(["--cc", args.gcc])
        start = perf_counter_ns()
        subprocess.run(command, check=True, timeout=300)
        metadata[linker] = {"build_ns": perf_counter_ns() - start}
        dlls[linker] = out / "cfjit-serial.dll"
        subprocess.run([sys.executable, "-B", HERE.parents[2] / "tests/win64/serial.py",
                        compiler, dlls[linker]], check=True, timeout=180)
    for key, path in dlls.items():
        metadata.setdefault(key, {}).update(bytes=path.stat().st_size, sha256=sha(path))
    (root / "reports/linkers.json").write_text(json.dumps(metadata, indent=2))
    bench(root, args.round, dlls)

    # Isolate runtime selection without altering the five-way rotation.
    variants = {"ucrt-heap": dlls["coffee"]}
    for crt in ("msvcrt", "ucrtbase"):
        output = root / ("serial-" + crt)
        subprocess.run([sys.executable, "-B", HERE.parents[1] / "build-serial.py",
                        "--compiler", compiler, "--output", output,
                        "--crt", crt, "--smoke"], check=True, timeout=300)
        variants[crt] = output / "cfjit-serial.dll"
    for crt, path in variants.items():
        check_imports(path, crt)
    (root / "reports/crt.json").write_text(json.dumps(
        {key: sha(path) for key, path in variants.items()}, indent=2))
    bench(root, args.round, variants, series="crt")


if __name__ == "__main__":
    main()
