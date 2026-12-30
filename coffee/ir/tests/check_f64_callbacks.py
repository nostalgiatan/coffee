"""Run against a native coffee2. Only the Python standard library is required."""
import ctypes as ct
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def bits(value):
    return struct.pack(">d", value).hex()


def check(library):
    dll = ct.CDLL(str(library))
    # No arithmetic in the relay. Preserve the exact bits even for a
    # quiet NaN with a payload, signed zero and the smallest subnormal.
    payload = struct.unpack(">d", bytes.fromhex("7ff8000000000123"))[0]
    values = (float.fromhex("0x1.0000000000001p0"), -0.0, payload, float.fromhex("0x1p-1074"))
    orders = ((), (0,), (1, 0), (2, 0, 1), (3, 1, 0, 2))
    for n, order in enumerate(orders):
        args = [ct.c_double] * n
        callback = ct.CFUNCTYPE(ct.c_double, *args)
        relay = getattr(dll, f"relay{n}")
        relay.argtypes, relay.restype = [callback, *args], ct.c_double
        observed = []

        def record(index, actual):
            observed.append((index, tuple(map(bits, actual))))
            return values[index]

        # Keep all closures live so a cached target cannot pass by address reuse.
        targets = [callback(lambda *xs, i=i: record(i, xs)) for i in range(len(values))]
        for index, target in enumerate(targets):
            inputs = (values[index:] + values[:index])[:n]
            observed.clear()
            result = relay(target, *inputs)
            expected = [(index, tuple(bits(inputs[i]) for i in order))]
            if observed != expected or bits(result) != bits(values[index]):
                raise AssertionError((library, n, expected, observed, bits(values[index]), bits(result)))


def main(compiler):
    src = Path(__file__).resolve().parent / "portable" / "typed_f64.cf"
    suffix = ".dll" if sys.platform == "win32" else ".dylib" if sys.platform == "darwin" else ".so"
    with tempfile.TemporaryDirectory(prefix="Coffee typed calls ") as tmp:
        for opt in (0, 1):
            output = Path(tmp) / f"relay{opt}{suffix}"
            subprocess.run([compiler, src, "-j", "1", "--verify", f"-O{opt}", "--shared", "-o", output],
                           cwd=tmp, check=True, timeout=120)
            # Drop all library handles before removing the directory on Windows.
            subprocess.run([sys.executable, "-B", Path(__file__).resolve(), "--probe", output],
                           check=True, timeout=30)
    print("PASS native typed f64 callbacks, arity 0-4, argument and return bits, O0/O1")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--probe":
        check(Path(sys.argv[2]))
    elif len(sys.argv) == 2:
        main(Path(sys.argv[1]).resolve(strict=True))
    else:
        raise SystemExit("usage: check_f64_callbacks.py COFFEE2")
