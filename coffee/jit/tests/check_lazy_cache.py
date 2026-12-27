"""Run with a branch-built coffee2 and the Linux POSIX libcfjit.so."""
from concurrent.futures import ThreadPoolExecutor
import ctypes as ct
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "perf"))
from demand import I64, PTR, compile_image, image_path, name, open_library


def check(ok, detail):
    if not ok:
        raise RuntimeError(detail)


def probe(library, module, index):
    lib = open_library(library)
    metrics, hits = lib.cfjit_owner_metrics, lib.cfjit_owner_cache_hits
    metrics.restype = hits.restype = I64
    metrics.argtypes, hits.argtypes = [I64, I64, PTR], [I64, I64]
    blob = Path(module).read_bytes()
    err = ct.create_string_buffer(256)
    image = ct.create_string_buffer(blob)
    before = len(os.listdir("/proc/self/fd"))
    owner = lib.create()
    check(owner > 0, "new owner")
    try:
        generation = lib.load(owner, image, len(blob), err, len(err))
        if index < 0:
            check(generation < 0, "corrupt source accepted")
            return
        check(generation > 0, err.value)
        ct.memset(image, 0, len(blob))  # The caller's bytes are no longer borrowed.
        value, result = I64(-37), I64()
        check(not lib.named(owner, name(index).encode(), ct.byref(value), 1,
                            ct.byref(result), err, len(err)), err.value)
        check(result.value == 7 * value.value + index + 1, result.value)
        counters = (I64 * 8)()
        check(not metrics(owner, generation, counters), "owner metrics")
        cached = hits(owner, generation)
        check(cached in (0, 1) and list(counters[:3]) == [64, 1, 1 - cached],
              (cached, list(counters)))
        print(json.dumps(cached))
    finally:
        check(not lib.close(owner), "owner close")
        check(len(os.listdir("/proc/self/fd")) == before, "file descriptor leak")


def regression(compiler, library, work):
    compile_image(compiler, work, 64)
    module = image_path(work, 64)
    directory = work / "cache"
    directory.mkdir(mode=0o700)

    def run(index=63, source=module, cache=directory):
        env = os.environ.copy()
        env.pop("CFJIT_UNIT_CACHE", None)
        if cache:
            env["CFJIT_UNIT_CACHE"] = str(cache)
        output = subprocess.check_output(
            [sys.executable, "-B", __file__, "--probe", library, source, str(index)],
            env=env, timeout=30, text=True)
        return json.loads(output) if index >= 0 else None

    check(run(cache=None) == 0, "cache should be opt-in")
    directory.chmod(0o755)
    check(run() == 0 and not list(directory.iterdir()), "accepted shared directory")
    directory.chmod(0o700)
    check(run() == 0 and run() == 1, "cold then cross-process cache hit")
    unit, = directory.glob("*.cim")
    manifest, = directory.glob("*.cfm")
    original = unit.read_bytes()
    check(run(0) == 0 and run(0) == 1, "distinct unit identity")
    check(len(list(directory.glob("*.cfm"))) == 1, "duplicate module snapshots")
    other, = (p for p in directory.glob("*.cim") if p != unit)
    for damaged in (original[:17], other.read_bytes(),
                    original[:-1] + bytes([original[-1] ^ 1])):
        unit.write_bytes(damaged)
        check(run() == 0 and run() == 1, "damaged unit failed to recover")
    bad_source = work / "invalid.cflib"
    blob = module.read_bytes()
    bad_source.write_bytes(blob[:-1] + bytes([blob[-1] ^ 1]))
    run(-1, bad_source)
    raw = manifest.read_bytes()
    manifest.write_bytes(raw[:-1] + bytes([raw[-1] ^ 1]))
    check(run() == 0, "module snapshot mismatch")
    race = work / "concurrent"
    race.mkdir(mode=0o700)
    with ThreadPoolExecutor(max_workers=4) as pool:
        initial = list(pool.map(lambda _: run(cache=race), range(4)))
    check(0 in initial and run(cache=race) == 1, "concurrent writers")
    check(len(list(race.iterdir())) == 2, "orphaned staging file or duplicate publication")
    print("PASS lazy unit cache, cross-process reuse, exact input, recovery, publication and FD balance")


if __name__ == "__main__":
    if sys.argv[1] == "--probe":
        probe(sys.argv[2], sys.argv[3], int(sys.argv[4]))
    else:
        with tempfile.TemporaryDirectory() as temp:
            regression(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), Path(temp))
