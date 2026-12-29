"""Fresh managed owners. Times include ctypes dispatch. Hot samples
average a loop of 256 calls with prepared arguments and verified results."""
import argparse
import ctypes as ct
import hashlib
import json
import math
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
from time import perf_counter_ns as clock, process_time_ns, sleep

I64, PTR = ct.c_int64, ct.c_void_p
CALLS = 256
CYCLE_SIZES = (1, 7, 32, 128, 512)
SCALES = (2, 8, 1024, 7)


class Binding(ct.Structure):
    _fields_ = [("opaque", I64 * 5)]


def open_library(path):
    lib = ct.CDLL(str(path))

    def fn(name, *args):
        proc = getattr(lib, "cfjit_" + name)
        proc.argtypes = args
        proc.restype = I64
        return proc

    lib.create = fn("owner_new")
    lib.close = fn("close", I64)
    lib.register = fn("register", I64, PTR, PTR)
    lib.load = fn("load", I64, PTR, I64, PTR, I64)
    signature = (I64, PTR, PTR, I64, PTR, PTR, I64)
    lib.named = fn("call_i64v", *signature)
    lib.progress = None
    if hasattr(lib, "cfjit_owner_progress"):
        lib.progress = fn("owner_progress", I64, I64, PTR)
    lib.budget = None
    if hasattr(lib, "cfjit_owner_budget"):
        lib.budget = fn("owner_budget", I64, I64, I64)
    lib.bind = None
    if hasattr(lib, "cfjit_bind_i64"):
        lib.bind = fn("bind_i64", I64, PTR, I64, PTR, PTR, I64)
        lib.bound = fn("call_bound_i64v", *signature)
        lib.batch = fn("map_bound_i64", I64, PTR, PTR, I64, PTR, I64, PTR, I64)
    return lib


def name(i):
    return f"demand_entry_{i:05d}"


def image_path(work, count):
    return work / f"demand-{count}.cflib"


def compile_image(compiler, work, count, target=None, *, callback=False):
    with tempfile.TemporaryDirectory() as temp:
        source = Path(temp).resolve() / "demand.cf"
        prefix, expr, key = "", "x * 7", count
        if callback:
            source.with_name("scale.cfc").write_text(
                "c def host_factor(x: int) -> int:\n", encoding="ascii")
            prefix = "from scale import host_factor of c\n\n"
            expr, key = "host_factor(x)", f"callback-{count}"
        source.write_text(prefix + "".join(
            f"c def {name(i)}(x: int) -> int:\n    return {expr} + {i + 1}\n\n"
            for i in range(count)), encoding="ascii")
        flags = [f"--target={target}"] if target else []
        subprocess.run([compiler, source, "-j", "1", "-O1", "--verify", *flags,
                        "--emit-lib=runtime", "-o", image_path(work, key)],
                       cwd=temp, check=True, timeout=300)


def checked(rc, error):
    if rc:
        raise RuntimeError(f"cfjit returned {rc}: {error.value!r}")


def prepare_scales(compiler, work, target=None):
    with tempfile.TemporaryDirectory() as temp:
        source = Path(temp).resolve() / "scales.cf"
        source.write_text("".join(
            f"c def scale_{k}(x: int) -> int: return x * {k} - 37\n"
            for k in SCALES), encoding="ascii")
        flags = [f"--target={target}"] if target else []
        subprocess.run([compiler, source, "-j", "1", "-O1", "--verify", *flags,
                        "--emit-lib=runtime", "-o", image_path(work, "scales")],
                       cwd=temp, check=True, timeout=60)


def measure_scales(lib, data):
    """Keep input, output, and checked binding alive for the whole run."""
    count = 65536
    values = (I64 * count)(*(i * 0x123456781234567 for i in range(count)))
    output = (I64 * count)()
    err = ct.create_string_buffer(512)
    image = ct.create_string_buffer(data)
    owner = lib.create()
    if owner <= 0:
        raise RuntimeError("owner creation failed")
    samples = {}
    try:
        if lib.load(owner, image, len(data), err, len(err)) <= 0:
            raise RuntimeError(err.value)
        for k in SCALES:
            entry = Binding()
            checked(lib.bind(owner, f"scale_{k}".encode(), 1, ct.byref(entry),
                             err, len(err)), err)
            expected = bytes((I64 * count)(*(x * k - 37 for x in values)))
            args = (owner, ct.byref(entry), values, count, output, 1, err, len(err))
            times = []
            for i in range(101):
                start = clock()
                rc = lib.batch(*args)
                elapsed = clock() - start
                checked(rc, err)
                if bytes(output) != expected:
                    raise ValueError(f"incorrect column for factor {k}")
                if i:
                    times.append(elapsed)
            samples[str(k)] = times
    finally:
        checked(lib.close(owner), err)
    return dict(sha256=hashlib.sha256(data).hexdigest(), image_bytes=len(data),
                samples_ns=samples, summary={k: summary(t) for k, t in samples.items()})


def short_cycles(lib, data, count, *, callback=False, clock=clock, prepared=None):
    """Separate owners, no second call or post-load metrics before close."""
    image = ct.create_string_buffer(data)
    err = ct.create_string_buffer(512)
    factor = ct.CFUNCTYPE(I64, I64)(lambda x: x * 7) if callback else None
    samples = []
    for i in range(101):
        index = i % count
        arg, out = I64(i - 50), I64()
        args = (name(index).encode(), ct.byref(arg), 1, ct.byref(out), err, len(err))
        start = clock()
        owner = lib.create()
        opened = clock()
        if owner <= 0:
            raise RuntimeError("owner creation failed")
        try:
            if callback:
                checked(lib.register(owner, b"host_factor", factor), err)
            ready = clock() if callback else opened
            if prepared is None:
                module = lib.load(owner, image, len(data), err, len(err))
            else:
                module = lib.cfjit_load_prepared(owner, prepared, err, len(err))
            loaded = clock()
            if module <= 0:
                raise RuntimeError(f"load returned {module}: {err.value!r}")
            rc = lib.named(owner, *args)
            returned = clock()
        finally:
            closed = lib.close(owner)
            end = clock()
        checked(rc, err)
        checked(closed, err)
        if out.value != arg.value * 7 + index + 1:
            raise RuntimeError("wrong short-cycle result")
        if i:
            row = dict(open=opened - start, load=loaded - ready, first=returned - loaded,
                       open_to_first=returned - start, close=end - returned, cycle=end - start)
            if callback:
                row["register"] = ready - opened
            samples.append(row)
    return dict(image_bytes=len(data), sha256=hashlib.sha256(data).hexdigest(),
                samples_ns=samples,
                summary={k: summary([row[k] for row in samples]) for k in samples[0]})


def sample(lib, image, size, count, ordinal):
    # The second distinct entry is half a module away in declaration order.
    first = ordinal % count
    second = (first + count // 2) % count
    key = ct.c_char_p(name(first).encode())
    other = ct.c_char_p(name(second).encode())
    arg = I64(ordinal + 17)
    result = I64()
    err = ct.create_string_buffer(512)
    tail = (ct.byref(arg), 1, ct.byref(result), err, len(err))
    ctx = lib.create()
    if ctx <= 0:
        raise RuntimeError("owner creation failed")
    times = {}
    cpu_start = process_time_ns()
    try:
        start = clock()
        module = lib.load(ctx, image, size, err, len(err))
        loaded = clock()
        if module <= 0:
            raise RuntimeError(f"load returned {module}: {err.value!r}")
        rc = lib.named(ctx, key, *tail)
        returned = clock()
        checked(rc, err)
        if result.value != 7 * arg.value + first + 1:
            raise RuntimeError("wrong first result")
        times["cpu_to_first"] = process_time_ns() - cpu_start
        times.update(load=loaded - start, first=returned - loaded, load_to_first=returned - start)
        if count > 1:
            start = clock()
            rc = lib.named(ctx, other, *tail)
            times["second"] = clock() - start
            checked(rc, err)
            if result.value != 7 * arg.value + second + 1:
                raise RuntimeError("wrong second result")

        inputs = (I64 * CALLS)(*(ordinal + i for i in range(CALLS)))
        expected = [7 * x + first + 1 for x in inputs]
        variants = [("hot_named", lib.named, ct.cast(key, PTR))]
        if lib.bind:
            binding = Binding()
            ptr = ct.cast(ct.pointer(binding), PTR)
            start = clock()
            rc = lib.bind(ctx, key, 1, ptr, err, len(err))
            times["bind"] = clock() - start
            checked(rc, err)
            variants.append(("hot_bound", lib.bound, ptr))
        if ordinal % 2:
            variants.reverse()
        for label, call, ref in variants:
            outputs = (I64 * CALLS)()
            args = [(ctx, ref, ct.byref(inputs, i * 8), 1, ct.byref(outputs, i * 8),
                     err, len(err)) for i in range(CALLS)]
            start = clock()
            for row in args:
                checked(call(*row), err)
            times[label] = (clock() - start) / CALLS
            if list(outputs) != expected:
                raise RuntimeError("wrong hot result")
        if lib.bind:
            outputs = (I64 * CALLS)()
            start = clock()
            rc = lib.batch(ctx, ptr, inputs, CALLS, outputs, 1, err, len(err))
            times["map_bound_per_item"] = (clock() - start) / CALLS
            checked(rc, err)
            if list(outputs) != expected:
                raise RuntimeError("wrong batch result")
    finally:
        start = clock()
        rc = lib.close(ctx)
        times["close"] = clock() - start
        if rc:
            raise RuntimeError(f"close returned {rc}")
    times["cpu_through_close"] = process_time_ns() - cpu_start
    return times


def steady(lib, image, size, count, ordinal):
    """Separate owner. Measure drained code without polling in the timed loop."""
    ctx = lib.create()
    if ctx <= 0:
        raise RuntimeError("owner creation failed")
    err = ct.create_string_buffer(512)
    index = ordinal % count
    key = ct.c_char_p(name(index).encode())
    x, out = I64(ordinal + 1), I64()
    args = (ctx, key, ct.byref(x), 1, ct.byref(out), err, len(err))
    stats = (I64 * 4)()
    try:
        cpu = process_time_ns()
        start = clock()
        module = lib.load(ctx, image, size, err, len(err))
        if module <= 0:
            raise RuntimeError(err.value)
        checked(lib.named(*args), err)
        if lib.progress:
            checked(lib.progress(ctx, module, stats), err)
            if lib.budget and stats[0]:
                checked(lib.budget(ctx, module, stats[0]), err)
            while True:
                checked(lib.progress(ctx, module, stats), err)
                if stats[3] or clock() - start > 15_000_000_000:
                    raise RuntimeError(f"background compilation stalled {list(stats)}")
                if stats[1] == stats[0]:
                    break
                sleep(.0002)
        times = dict(all_ready=clock() - start, cpu_to_ready=process_time_ns() - cpu)
        start = clock()
        for _ in range(CALLS):
            checked(lib.named(*args), err)
        times["steady_named"] = (clock() - start) / CALLS
        if out.value != x.value * 7 + index + 1:
            raise RuntimeError("wrong steady result")
    finally:
        start = clock()
        checked(lib.close(ctx), err)
        closed = clock() - start
    times["steady_close"] = closed
    return times


def summary(values):
    ordered = sorted(values)
    n = len(values)
    return dict(n=n, p50=statistics.median(ordered),
                p95=ordered[math.ceil(n * .95) - 1], p99=ordered[math.ceil(n * .99) - 1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="coffee2 executable or prepared directory")
    parser.add_argument("library", type=Path, help="shared library or preparation output directory")
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--prepare", metavar="TARGET", help="cross-compile images only")
    parser.add_argument("--large", action="store_true", help="include 10,000 functions")
    args = parser.parse_args()
    source = args.source.resolve()
    library = args.library.resolve()
    sizes = [*CYCLE_SIZES, 2048] + ([10000] if args.large else [])
    if args.prepare:
        if args.output or source.is_dir():
            parser.error("expected COFFEE2 DIRECTORY --prepare TARGET")
        library.mkdir(parents=True, exist_ok=True)
        for count in sizes:
            compile_image(source, library, count, args.prepare)
        compile_image(source, library, 7, args.prepare, callback=True)
        prepare_scales(source, library, args.prepare)
        from jit_stages import build_images
        build_images(source, library, args.prepare)
        return
    if not args.output:
        parser.error("expected COFFEE2_OR_DIRECTORY JITLIB OUTPUT.json")
    lib = open_library(library)
    report = dict(platform=platform.platform(), python=platform.python_version(),
                  hot_calls=CALLS, binding=bool(lib.bind), unit="ns", sizes={}, cycles={})

    def read_image(count, *, callback=False):
        key = f"callback-{count}" if callback else count
        if source.is_dir():
            return image_path(source, key).read_bytes()
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp).resolve()
            compile_image(source, work, count, callback=callback)
            return image_path(work, key).read_bytes()

    for count in sizes:
        data = read_image(count)
        if count in CYCLE_SIZES:
            report["cycles"][str(count)] = short_cycles(lib, data, count)
        if count == 7:
            report["cycles"]["callback-7"] = short_cycles(
                lib, read_image(7, callback=True), 7, callback=True)
        image = ct.create_string_buffer(data)
        sample(lib, image, len(data), count, 0)
        samples = [sample(lib, image, len(data), count, i) for i in range(100)]
        for i, row in enumerate(samples):
            row.update(steady(lib, image, len(data), count, i))
        metrics = {k: summary([row[k] for row in samples]) for k in samples[0]}
        report["sizes"][str(count)] = dict(image_bytes=len(data),
                                          sha256=hashlib.sha256(data).hexdigest(),
                                          samples_ns=samples, summary=metrics)
        print(f"{count:5} functions, load to first {metrics['load_to_first']['p50']:.0f} ns",
              flush=True)
        if count == 512:
            from lifetime import lifecycle
            report["closed_owners"] = lifecycle(lib, image, len(data), count, name, checked)
            if hasattr(lib, "cfjit_owner_metrics"):
                from packing import history, traverse, PERIODS
                report["packing"] = traverse(lib, image, len(data))
                report["history"] = history(lib, image, len(data))
                report["periodic"] = history(lib, image, len(data), PERIODS)
    if lib.bind:
        with tempfile.TemporaryDirectory() as temp:
            dest = source if source.is_dir() else Path(temp).resolve()
            if not source.is_dir():
                prepare_scales(source, dest)
            report["scales"] = measure_scales(lib, image_path(dest, "scales").read_bytes())
    if hasattr(lib, "cfjit_owner_metrics"):
        from jit_stages import collect, build_images
        with tempfile.TemporaryDirectory() as temp:
            dest = source if source.is_dir() else Path(temp).resolve()
            if not source.is_dir():
                build_images(source, dest)
            report["jit_stages"] = collect(lib, dest, args.output.stem.split("-")[0])
    args.output.write_text(json.dumps(report) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
