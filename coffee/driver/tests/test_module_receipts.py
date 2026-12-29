"""Run with python3 -B coffee/driver/tests/test_module_receipts.py path/to/coffee2."""
from pathlib import Path
import subprocess
import sys
import tempfile


def check(tool, work):
    exe = work / "app.exe"
    cache = work / "obj"
    source = work / "entry.cf"
    leaf = work / "leaf.cf"
    command = [tool, "entry.cf", "--modules", "obj", "-j", "1",
               "--verify", "--time=trace", "-o", exe.name]

    def build(value, hit):
        result = subprocess.run(command, cwd=work, capture_output=True, timeout=60)
        log = result.stdout + result.stderr
        if result.returncode or (b"manifest hit" in log) != hit:
            raise AssertionError(log)
        if subprocess.run([exe], cwd=work, timeout=10).returncode != value:
            raise AssertionError("unexpected linked result")
        return log

    source.write_bytes(b"from leaf import value\ndef main() -> int: return value()\n")
    leaf.write_bytes(b"def value() -> int: return 11\n")
    build(11, False)
    build(11, True)
    leaf.write_bytes(leaf.read_bytes() + b"# no code changes\n")
    if b"0 compiled" not in build(11, False):
        raise AssertionError("comment edit rebuilt a unit")
    build(11, True)

    obj, = cache.glob("leaf_*.o")
    for ext in (".key", ".rt", ".o", ".cflib.key", ".cflib"):
        path = obj.with_suffix(ext)
        original = path.read_bytes()
        # A length check alone cannot detect a changed payload.
        changed = bytearray(original)
        changed[len(changed) // 2] ^= 1
        for damaged in (original + b"x", original[:-1], changed):
            path.write_bytes(damaged)
            build(11, False)
            if path.read_bytes() != original:
                raise AssertionError(f"failed to restore {path.name}")
            build(11, True)
    leaf.write_bytes(b"def value() -> int: return 17\n")
    build(17, False)
    build(17, True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        check(Path(sys.argv[1]).resolve(), Path(directory))
