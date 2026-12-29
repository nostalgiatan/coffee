"""Sample compiled work outside every timed lifecycle trial."""
import ctypes as ct
import subprocess
import tempfile
from pathlib import Path

WIDTHS = (1, 9, 10, 127, 128, 512)
FIELDS = ("logical decoded compiled mapped_bytes background_cpu_ns demands hot speculative "
          "groups ready upgrades failed").split()


def build_images(compiler, work, target=None):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp).resolve() / "stages.cf"
        flags = [f"--target={target}"] if target else []
        for width in WIDTHS:
            for mixed in (False, True):
                if mixed and width == 1:
                    continue
                source = "let hits = 0\n\nc def bump(x: int) -> int:\n    hits += 1\n    return hits + x\n\n" if mixed else ""
                source += "".join(f"c def item{i}(x: int) -> int: return x * 7 + {i}\n\n"
                                  for i in range(int(mixed), width))
                path.write_text(source, encoding="ascii")
                kind = "mixed" if mixed else "pure"
                subprocess.run([compiler, path, "-j", "1", "-O1", "--verify", *flags,
                                "--emit-lib=runtime", "-o", work / f"stages-{kind}-{width}.cflib"],
                               cwd=tmp, check=True, timeout=90)


def collect(lib, directory, prefix):
    i, p = ct.c_int64, ct.c_void_p
    metrics = lib.cfjit_owner_metrics
    metrics.argtypes, metrics.restype = [i, i, p], i
    replace = lib.cfjit_owner_replace
    replace.argtypes, replace.restype = [i, i, p, i, p, i], i
    rows = []
    for kind in ("pure", "mixed"):
        for width in WIDTHS:
            if kind == "mixed" and width == 1:
                continue
            data = (directory / f"stages-{kind}-{width}.cflib").read_bytes()
            h = lib.create()
            if h <= 0:
                raise RuntimeError("cannot create managed context")

            def snapshot(stage):
                a, b = (i * 8)(), (i * 4)()
                if metrics(h, mod, a) or lib.progress(h, mod, b) or a[0] != width or b[3]:
                    raise ValueError(f"bad counters {kind} {width} {stage}")
                rows.append(dict(phase=f"{prefix}.{kind}.{width}.{stage}", **dict(zip(FIELDS, [*a, *b]))))

            try:
                mod = lib.load(h, data, len(data), None, 0)
                if mod <= 0:
                    raise RuntimeError("stage load failed")
                snapshot("load")
                token = (i * 5)()
                if lib.bind(h, f"item{width-1}".encode(), 1, token, None, 0):
                    raise RuntimeError("stage bind failed")
                snapshot("bind")
                arg, out = i(-3), i()
                if lib.bound(h, token, ct.byref(arg), 1, ct.byref(out), None, 0) or out.value != width - 22:
                    raise RuntimeError("incorrect bound result")
                snapshot("call")
                mod = replace(h, mod, data, len(data), None, 0)
                if mod <= 0 or lib.bound(h, token, ct.byref(arg), 1, ct.byref(out), None, 0) != -2:
                    raise RuntimeError("invalid replacement or old binding remained live")
                snapshot("replace")
            finally:
                if lib.close(h):
                    raise RuntimeError("stage close failed")
    return rows
