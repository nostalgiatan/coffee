"""Inspect one trusted native Coffee library. Use the same CPU and OS as the library."""
import argparse
import ctypes as ct
import json
from pathlib import Path

FLAGS = ("threaded", "owner", "swap", "worker", "sandbox", "fork_isolated", "async_jobs", "source")
PROFILES = {
    "threaded": (1, "new load call_i64v close register_parallel map_i64"),
    "swap": (4, "swap"),
    "isolated": (32, "call_i64_isolated run_i64_isolated call_i64v_isolated "
                     "run_i64v_isolated call_void_isolated run_void_isolated"),
    "executor": (2, "owner_new free load load_constant_i64 call_i64v"),
    "source": (128, "new load_source call_i64v free"),
    "worker": (8, "run"),
    "sandbox": (16, "run"),
    "jobs": (64, "submit_i64v submit_void wait cancel cancel_all"),
    "prepared": (2, "owner_new prepare load_prepared prepared_release close"),
}


def probe(path, smoke_source=False):
    lib = ct.CDLL(str(path.resolve(strict=True)))
    caps = lib.cfjit_caps
    caps.argtypes, caps.restype = [], ct.c_int64
    mask = caps()
    if mask < 0:
        raise ValueError("invalid cfjit_caps result")
    report = {
        "path": str(path),
        "caps": hex(mask),
        "flags": [n for bit, n in enumerate(FLAGS) if mask & (1 << bit)],
        "profiles": {},
    }
    for name, (bits, suffixes) in PROFILES.items():
        missing = ["cfjit_" + s for s in suffixes.split() if not hasattr(lib, "cfjit_" + s)]
        report["profiles"][name] = {
            "ok": not missing and mask & bits == bits,
            "missing_caps": hex(bits & ~mask),
            "missing_symbols": missing,
        }
    if smoke_source and report["profiles"]["source"]["ok"]:
        check_source(lib)
        report["source_smoke"] = "passed"
    return report


def check_source(lib):
    """Compile, reject a malformed unit and verify the first module still runs."""
    i, p = ct.c_int64, ct.c_void_p

    def bind(name, result, *args):
        fn = getattr(lib, "cfjit_" + name)
        fn.argtypes, fn.restype = args, result
        return fn

    new = bind("new", i)
    free = bind("free", None, i)
    load = bind("load_source", i, i, p, i, p, i)
    call = bind("call_i64v", i, i, p, p, i, p, p, i)
    ctx = new()
    if ctx <= 0:
        raise ValueError("cannot create context")
    try:
        err = ct.create_string_buffer(512)
        unit = b"c def twice(x: int) -> int: return x * 2\n"
        if load(ctx, unit, len(unit), err, len(err)) <= 0:
            raise ValueError(f"valid source rejected: {err.value!r}")
        if load(ctx, b"?", 1, err, len(err)) != -101:
            raise ValueError("expected front-end failure for malformed unit")
        arg, out = i(-21), i()
        if call(ctx, b"twice", ct.byref(arg), 1, ct.byref(out), err, len(err)) != 0 or out.value != -42:
            raise ValueError("module failed after rejected load")
    finally:
        free(ctx)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("library", type=Path)
    p.add_argument("--require", action="append", choices=sorted(PROFILES), default=[])
    p.add_argument("--smoke-source", action="store_true", help="require and run a trusted source unit")
    args = p.parse_args()
    if args.smoke_source:
        args.require.append("source")
    try:
        report = probe(args.library, args.smoke_source)
    except (AttributeError, OSError, ValueError) as exc:
        p.error(str(exc))
    print(json.dumps(report, indent=2))
    raise SystemExit(int(any(not report["profiles"][key]["ok"] for key in args.require)))
