"""Probe Win64 nonvolatile registers in an installed SDK. Requires x64 MSVC tools."""
import ctypes as ct
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


SOURCE = """
c def calc(a: float, b: float, c: float, d: float) -> float:
    return (a * b + c * d) * (a + d)
c def nested(a: float, b: float, c: float, d: float) -> float:
    return calc(a, b, c, d) + d
# Keep the helper above the default inline budget for the tier upgrade.
def helper(a: float, b: float) -> float:
    let y = a * b
    y = y * 2.0 + a
    y = y * 2.0 + b
    y = y * 2.0 + a
    y = y * 2.0 + b
    y = y * 2.0 + a
    return y * 2.0 + b
c def warmed(a: float, b: float, c: float, d: float) -> float:
    return helper(a, b) + helper(c, d)
c def integers(a: int, b: int, c: int, d: int) -> int:
    return (a * b + c * d) * (a + d)
c def leaf(a: int, b: int) -> int:
    return a * b
c def pressure(a: int, b: int, c: int, d: int, e: int, f: int, g: int, h: int) -> int:
    return (a + h) * (b + g) + (c + f) * (d + e)
"""
I, D, P = ct.c_int64, ct.c_double, ct.c_void_p
CALLBACK = ct.CFUNCTYPE(None, I, P)


def assemble(work):
    ml = shutil.which("ml64.exe")
    if not ml:
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        lines = subprocess.check_output(
            [vswhere, "-latest", "-products", "*", "-utf8", "-find",
             r"VC\Tools\MSVC\*\bin\Hostx64\x64\ml64.exe"], encoding="utf8").splitlines()
        if not lines:
            raise RuntimeError("Install the MSVC x64 build tools for the ABI probe")
        ml = lines[0]
    source = Path(__file__).resolve().with_name("abi_probe.asm")
    subprocess.run([ml, "/nologo", "/c", source], cwd=work, check=True)
    subprocess.run([Path(ml).with_name("link.exe"), "/nologo", "/dll", "/noentry",
                    "/nodefaultlib", "/export:probe", "/export:clobber", "abi_probe.obj",
                    "/out:probe.dll"], cwd=work, check=True)


def bind(lib, name, result, *args):
    f = getattr(lib, name)
    f.argtypes = args
    f.restype = result
    return f


def check(sdk, work):
    test = ct.CDLL(str(work / "probe.dll"))
    probe = bind(test, "probe", ct.c_int, P, I, P, P)
    assert probe(test.clobber, 0, None, None) == 17, "register probe self-test failed"
    lib = ct.CDLL(str(sdk / "cfjit.dll"))
    load = bind(lib, "cfjit_load", I, I, P, I, P, I)
    close = bind(lib, "cfjit_close", I, I)
    raw = bind(lib, "cfjit_unsafe_sym", P, I, ct.c_char_p)
    progress = bind(lib, "cfjit_owner_progress", I, I, I, P)
    named = bind(lib, "cfjit_call_f64v", I, I, ct.c_char_p, P, I, P, P, I)
    named_i = bind(lib, "cfjit_call_i64v", I, I, ct.c_char_p, P, I, P, P, I)
    scope = bind(lib, "cfjit_with_scope", I, I, I, ct.c_char_p, I, CALLBACK, P, P, I)
    inputs = (D * 4)(1, 2, 3, 4)
    err = ct.create_string_buffer(512)
    for variant in ("small", "large", "adaptive"):
        dll = ct.CDLL(str(work / (variant + ".dll")))
        data = (work / (variant + ".cflib")).read_bytes()
        for managed in (False, True):
            ctx = bind(lib, "cfjit_owner_new" if managed else "cfjit_new", I)()
            assert ctx > 0
            try:
                module = load(ctx, data, len(data), err, len(err))
                assert module > 0, err.value
                stats = (I * 4)()
                if managed:
                    assert not progress(ctx, module, stats)
                    assert (stats[0] > 0) == (variant != "small") and stats[1] == 0, list(stats)
                for name, kind, arity, expected in (("calc", D, 4, 70), ("nested", D, 4, 74),
                                                    ("warmed", D, 4, 1190),
                                                    ("integers", I, 4, 70), ("leaf", I, 2, 2),
                                                    ("pressure", I, 8, 162)):
                    symbol = name.encode()
                    address = raw(ctx, symbol)
                    if managed:
                        assert not address
                    else:
                        assert address
                        fn = ct.CFUNCTYPE(kind, *([kind] * arity))
                        for origin, target in (("AOT", getattr(dll, name)), ("JIT", address)):
                            mask = probe(target, 0, None, None)
                            assert not mask, (variant, origin, name, hex(mask))
                            assert fn(ct.cast(target, P).value)(*range(1, arity + 1)) == expected
                    if kind is I:
                        args = (I * arity)(*range(1, arity + 1))
                        out = I()
                        assert not named_i(ctx, symbol, args, arity, ct.byref(out), err, len(err)), err.value
                        assert out.value == expected
                    else:
                        out = D()
                        # Pass the 64-call threshold before probing the promoted entry.
                        repeat = 80 if managed and variant == "adaptive" and name == "warmed" else 1
                        for _ in range(repeat):
                            assert not named(ctx, symbol, inputs, 4, ct.byref(out), err, len(err)), err.value
                            assert out.value == expected, (name, out.value)
                        if repeat > 1:
                            deadline = time.monotonic() + 10
                            while True:
                                assert not progress(ctx, module, stats)
                                if stats[2] > 0:
                                    break
                                assert not stats[3] and time.monotonic() < deadline, list(stats)
                                time.sleep(.005)
                        masks = []
                        out.value = 0

                        @CALLBACK
                        def invoke(token, unused):
                            masks.append(probe(lib.cfjit_scope_f64v, token, inputs, ct.byref(out)))

                        assert not scope(ctx, module, symbol, 512 + 4, invoke, None, err, len(err)), err.value
                        assert masks == [0] and out.value == expected, (name, masks, out.value)
                if managed:
                    assert not progress(ctx, module, stats)
                    assert not stats[3] and (stats[1] > 0) == (variant != "small"), list(stats)
            finally:
                assert not close(ctx)


def main(sdk):
    with tempfile.TemporaryDirectory(prefix="Coffee ABI ") as tmp:
        work = Path(tmp)
        assemble(work)
        fillers = "".join(f"c def more{i}(v: int) -> int:\n    return v + {i}\n" for i in range(128))
        for name, opt, extra in (("small", "-O1", ""), ("large", "-O3", fillers),
                                 ("adaptive", "-O1", fillers)):
            (work / "entry.cf").write_text(SOURCE + extra)
            for mode, suffix in (("--shared", ".dll"), ("--emit-lib=runtime", ".cflib")):
                subprocess.run([sdk / "coffee2.exe", "entry.cf", opt, "--verify", "-j", "1",
                                mode, "-o", name + suffix], cwd=work, check=True, timeout=60)
        # A separate process releases all loaded DLLs before cleanup.
        subprocess.run([sys.executable, "-B", Path(__file__).resolve(), sdk, work],
                       check=True, timeout=60)
    print("PASS Win64 register preservation for AOT, eager, deferred and promoted JIT calls")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    kit = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 2:
        main(kit)
    else:
        check(kit, Path(sys.argv[2]))
