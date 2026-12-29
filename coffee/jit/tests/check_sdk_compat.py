"""Run python3 -B check_sdk_compat.py RELEASE_SDK CANDIDATE_SDK on a native JIT host.

Use extracted, trusted SDK roots for the same target. Each runtime runs in
its own process with the release's Python binding and both compilers' CFL2s.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


WIDTHS = (1, 10, 512)


def tool(sdk, name):
    return sdk / (name + ".exe") if os.name == "nt" else sdk / "bin" / name


def check_runtime(release, runtime, work):
    os.environ["CFJIT_LIB_DIR"] = str(runtime if os.name == "nt" else runtime / "lib")
    bindings = release / "bindings" / "python"
    sys.path.insert(0, str(bindings))
    import cfjit

    assert Path(cfjit.__file__).resolve() == (bindings / "cfjit.py").resolve()
    assert cfjit.caps() & cfjit.CAP_OWNER
    for width in WIDTHS:
        images = [(work / f"{width}-{i}.cflib").read_bytes() for i in range(2)]
        for side, data in enumerate(images):
            with cfjit.Context.owner_new() as ctx:
                mod = ctx.load(data)
                for i in reversed(range(width)):
                    assert ctx.call_i64(f"item{i}", -13) == -91 + i + side
                inputs = [11, -2, 0, 3]
                assert ctx.map_i64("item0", inputs) == [x * 7 + side for x in inputs]
                for damaged in (data[:-1], data[:-1] + bytes([data[-1] ^ 1])):
                    try:
                        ctx.owner_replace(mod, damaged)
                    except cfjit.JitError:
                        pass
                    else:
                        raise AssertionError("accepted corrupt replacement")
                    assert ctx.call_i64("item0", 10) == 70 + side
                ctx.owner_replace(mod, images[1 - side])
                assert ctx.call_i64("item0", 10) == 71 - side
                ctx.owner_drain()
            if sys.platform != "darwin":
                assert cfjit.caps() & cfjit.CAP_WORKER
                assert cfjit.run_i64(data, "item0", 9, mode="worker", timeout_ms=5000,
                                     exe=tool(runtime, "cfjit")) == 63 + side
    print(f"PASS {runtime.name} with both CFL2 producers and {release.name} binding")


def compare(release, candidate, work):
    compilers = [tool(sdk, "coffee2") for sdk in (release, candidate)]
    for width in WIDTHS:
        for side, compiler in enumerate(compilers):
            # Keep signatures identical and make a successful replacement observable.
            source = work / "rule.cf"
            source.write_text("".join(
                f"c def item{i}(x: int) -> int:\n    return x * 7 + {i + side}\n\n"
                for i in range(width)), encoding="ascii")
            image = work / f"{width}-{side}.cflib"
            subprocess.run([compiler, source, "-j", "1", "-O1", "--verify",
                            "--emit-lib=runtime", "-o", image], cwd=work, check=True, timeout=90)
            for reader in compilers:
                subprocess.run([reader, "--check-lib", image, "--entry=item0",
                                "--signature=(i64)->i64"], cwd=work, check=True, timeout=30)
    for runtime in (release, candidate):
        subprocess.run([sys.executable, "-B", Path(__file__).resolve(), release, runtime, work],
                       cwd=work, check=True, timeout=120)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    if len(sys.argv) == 4:
        check_runtime(*map(Path, sys.argv[1:]))
    elif len(sys.argv) == 3:
        with tempfile.TemporaryDirectory() as directory:
            compare(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), Path(directory))
    else:
        raise SystemExit(__doc__)
