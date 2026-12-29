"""Run with python3 -B coffee/driver/tests/test_library_json.py path/to/coffee2."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


# Include equal CPU/OS pairs that differ only in ABI or ISA profile.
TARGETS = {
    "x86_64-linux": ("sysv", 0),
    "x86_64-linux-ms": ("win64", 0),
    "aarch64-linux": ("aapcs64", 0),
    "riscv64-linux": ("lp64d", 0),
    "riscv64-linux-rva22": ("lp64d", 3),
    "riscv64-linux-rva23": ("lp64d", 7),
    "x86_64-windows": ("win64", 0),
    "aarch64-windows": ("winarm64", 0),
    "x86_64-macos": ("sysv", 0),
    "aarch64-macos": ("darwinpcs", 0),
    "x86_64-freebsd": ("sysv", 0),
    "aarch64-freebsd": ("aapcs64", 0),
    "riscv64-freebsd": ("lp64d", 0),
}


def checksum(data):
    h = 2166136261
    for b in data[8:]:
        h = ((h ^ b) * 16777619) & 0xffffffff
    data[4:8] = h.to_bytes(4, "little")
    return data


def check(tool, work):
    def run(*args, status=0, error=""):
        p = subprocess.run([tool, *args], cwd=work, capture_output=True,
                           text=True, encoding="utf-8", timeout=30)
        if p.returncode != status or error not in p.stdout:
            raise AssertionError((args, p.returncode, p.stdout, p.stderr))
        if status and '{"format":' in p.stdout:
            raise AssertionError("partial library report on failure")
        return p.stdout

    def inspect(*args):
        return json.loads(run("--inspect-lib", *args, "--json"))

    (work / "entry.cf").write_text(
        "c def twice(x: int) -> int: return x * 2\n", encoding="utf-8")
    run("entry.cf", "--emit-lib", "-o", "portable.cflib")
    portable = inspect("portable.cflib", "--entry=twice", "--target=x86_64-windows")
    assert portable["format"] == "CFL2" and portable["profile"] == "portable"
    assert portable["decode_target"] == "x86_64-windows"
    assert portable["signature"] == "(i64)->i64"
    for field in ("target", "version", "os", "cpu", "abi", "extensions",
                  "features", "build", "opt", "external_symbols"):
        assert portable[field] is None, field
    run("--json", "--check-lib", "portable.cflib", "--features=fast",
        status=1, error="does not record build features")

    for target, (abi, extensions) in TARGETS.items():
        run("entry.cf", "--emit-lib=runtime", "--target=" + target, "-O3",
            "--verify", "--features=shape,fast", "-o", "sample.bin")
        record = inspect("sample.bin", "--features=fast,shape")
        cpu, system, *_ = target.split("-")
        strict = run("--json", "--check-lib", "sample.bin", "--target=" + target)
        assert json.loads(strict) == record
        # The producer includes platform-specific globals on some targets.
        gl, literals = record.pop("globals"), record.pop("literal_bytes")
        counts = f"functions=1 globals={gl} literal_bytes={literals}"
        assert gl >= 0 and literals >= 0 and counts in run("--inspect-lib", "sample.bin")
        assert record == {
            "format": "CFL2", "profile": "runtime", "version": 2,
            "target": target, "decode_target": target, "os": system, "cpu": cpu,
            "abi": abi, "extensions": extensions, "build": 0, "opt": 3,
            "features": ["shape", "fast"], "external_symbols": [],
            "functions": 1,
        }, record
        wrong = "x86_64-linux" if target == "x86_64-windows" else "x86_64-windows"
        run("--inspect-lib", "sample.bin", "--json", "--target=" + wrong,
            status=1, error="target mismatch")

    (work / "host.cfc").write_text(
        "c def host_scale(x: int) -> int:\nc def host_log(x: int) -> int:\n"
        "c def unused(x: int) -> int:\n", encoding="utf-8")
    (work / "plugin.cf").write_text(
        "from host import host_scale, host_log, unused of c\n\n"
        "def helper(x: int) -> int: return x + 1\n\n"
        "c def compute(x: int) -> int:\n"
        "    return host_scale(helper(x)) + host_scale(x)\n\n"
        "c def other(x: int) -> int: return host_log(x)\n", encoding="utf-8")
    run("plugin.cf", "-O0", "-I", ".", "--emit-lib=runtime", "--verify",
        "--target=aarch64-macos", "-o", "plugin.cflib")
    options = ("--entry=compute", "--signature=(i64)->i64")
    result = inspect("plugin.cflib", *options)
    assert result["external_symbols"] == ["host_scale", "host_log"], result
    assert result["entry"] == "compute" and result["signature"] == "(i64)->i64"
    assert result["features"] == [] and result["local_calls"] == 1
    assert result["record_bytes"] > 0
    text = run("--inspect-lib", "plugin.cflib", *options)
    assert "target=aarch64-macos: decode OK" in text and "local_calls=1" in text
    run("--inspect-lib", "plugin.cflib", "--json", "--features=missing",
        status=1, error="feature mismatch")
    run("--inspect-lib", "plugin.cflib", "--json", "--entry=absent",
        status=1, error="not found")
    run("--inspect-lib", "plugin.cflib", "--json", "--entry=compute",
        "--signature=()->i64", status=1, error="signature mismatch")
    run("--inspect-lib", "plugin.cflib", "--json", "--json",
        status=2, error="expected one --json")
    run("entry.cf", "--json", status=2, error="use --json with")

    path = work / "invalid.cflib"
    original = (work / "plugin.cflib").read_bytes()
    data = bytearray(original)
    data[12] ^= 2
    path.write_bytes(data)
    run("--inspect-lib", path.name, "--json", status=1, error="checksum mismatch")
    data = bytearray(original)
    data[29] = 1
    path.write_bytes(checksum(data))
    run("--inspect-lib", path.name, "--json", status=1, error="unsupported CFL2")
    # Point the first directory row past its original body. The checksum
    # remains valid and the requested entry is a different function.
    data = bytearray(original)
    index = int.from_bytes(data[-4:], "little")
    assert data[index] == 6  # three records, zigzag encoding
    data[index + 1] ^= 1
    path.write_bytes(checksum(data))
    run("--inspect-lib", path.name, "--json", *options, status=1, error="CFL2")
    # Keep the directory intact and change only a body identity. A reader
    # that trusts the index or decodes just the selected entry would miss it.
    data = bytearray(original)
    first = int.from_bytes(data[index + 1:index + 5], "little")
    assert 0 < data[first] < 128
    data[first] = 0
    path.write_bytes(checksum(data))
    run("--inspect-lib", path.name, "--json", "--entry=other",
        status=1, error="function index or signature mismatch")
    # A malformed name must not be silently replaced with another name.
    data = bytearray(original)
    data[data.index(b"host_scale")] = 0xff
    path.write_bytes(checksum(data))
    run("--inspect-lib", path.name, "--json", status=1, error="invalid CFL2 external symbol")
    data = bytearray(original)
    data[data.index(b"host_scale")] = ord('"')
    path.write_bytes(checksum(data))
    assert inspect(path.name)["external_symbols"] == ['"ost_scale', "host_log"]
    # An inventory can exceed both the pipe buffer and one writer chunk.
    names = ["host_" + "x" * 70 + str(i) for i in range(880)]
    declarations = "".join(f"c def {name}(x: int) -> int:\n" for name in names)
    (work / "many.cfc").write_text(declarations, encoding="utf-8")
    imports = "from many import " + ", ".join(names) + " of c\n\n"
    body = "".join(f"c def run{i}(x: int) -> int: return {name}(x)\n"
                   for i, name in enumerate(names))
    (work / "wide.cf").write_text(imports + body, encoding="utf-8")
    run("wide.cf", "-I", ".", "--emit-lib=runtime", "--target=aarch64-macos",
        "--verify", "-o", "wide.cflib")
    raw = run("--inspect-lib", "wide.cflib", "--json")
    assert len(raw) > 65536 and sorted(json.loads(raw)["external_symbols"]) == sorted(names)
    print("CFL2 JSON checks passed for portable files and", len(TARGETS), "runtime targets")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("run without -O")
    with tempfile.TemporaryDirectory() as folder:
        check(Path(sys.argv[1]).resolve(strict=True), Path(folder))
