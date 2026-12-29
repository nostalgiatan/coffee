"""Same-process control for runner drift, separate from fresh-process churn."""
import argparse
import csv
import ctypes as ct
import hashlib
import json
import sys
from pathlib import Path
from time import thread_time_ns

from demand import I64, checked, clock, image_path, name, open_library, summary

WIDTH = 512
PAIRS = 10_000


def cycle(lib, image, size, index, value):
    arg, out = I64(value), I64()
    err = ct.create_string_buffer(512)
    args = (name(index).encode(), ct.byref(arg), 1, ct.byref(out), err, len(err))
    cpu = thread_time_ns()
    start = clock()
    owner = lib.create()
    opened = clock()
    if owner <= 0:
        raise RuntimeError("owner creation failed")
    try:
        if lib.load(owner, image, size, err, len(err)) <= 0:
            raise RuntimeError(f"load failed: {err.value!r}")
        loaded = clock()
        rc = lib.named(owner, *args)
        returned = clock()
    finally:
        closed = lib.close(owner)
        end = clock()
        cpu = thread_time_ns() - cpu
    checked(rc, err)
    checked(closed, err)
    if out.value != value * 7 + index + 1:
        raise RuntimeError("incorrect interleaved result")
    return dict(open=opened - start, load=loaded - opened, first=returned - loaded,
                close=end - returned, cycle=end - start, thread_cpu=cpu)


def compare(dest, round_id, shared_image=None):
    order = ("previous", "candidate")
    if round_id == 2:
        order = order[::-1]
    if shared_image is None:
        data = image_path(Path(order[0]), WIDTH).read_bytes()
        if data != image_path(Path(order[1]), WIDTH).read_bytes():
            raise ValueError("interleaved inputs differ")
    else:
        data = shared_image.read_bytes()
    image = ct.create_string_buffer(data)
    library = {"win32": "cfjit.dll", "darwin": "libcfjit.dylib"}.get(sys.platform, "libcfjit.so")
    libs = {side: open_library((Path(side) / library).resolve()) for side in order}
    for fn in ("create", "load", "named", "close"):
        if len({ct.cast(getattr(lib, fn), ct.c_void_p).value for lib in libs.values()}) != 2:
            raise RuntimeError(f"both runtimes resolve to the same {fn} entry")

    rows = []
    for pair in range(-WIDTH, PAIRS):
        # Traverse all entries once per block. Flip the leading side on
        # each pass so the same entry is not always first for one build.
        index = (71 * pair) % WIDTH
        reverse = (pair + pair // WIDTH) % 2
        for pos, side in enumerate(order[::-1] if reverse else order):
            sample = cycle(libs[side], image, len(data), index, pair + 7)
            if pair >= 0:
                rows.append(dict(pair=pair, position=pos, side=side, entry=index, **sample))

    with (dest / "interleaved.csv").open("x", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    times = {side: {key: summary([row[key] for row in rows if row["side"] == side])
                    for key in ("open", "load", "first", "close", "cycle", "thread_cpu")}
             for side in order}
    report = dict(round=round_id, load_order=order, width=WIDTH, warmup_pairs=WIDTH,
                  pairs=PAIRS, sha256=hashlib.sha256(data).hexdigest(), summary_ns=times)
    with (dest / "interleaved.json").open("x") as stream:
        json.dump(report, stream, indent=2)
    print(json.dumps(report))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("round", type=int, choices=(1, 2))
    parser.add_argument("--image", type=Path, help="one prebuilt demand image used for both libraries")
    args = parser.parse_args()
    compare(args.output, args.round, args.image)
