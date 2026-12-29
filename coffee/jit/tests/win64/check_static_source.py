"""Check a self-contained Win64 Coffee host, including its PE import table."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


def dependencies(image):
    def read(fmt, offset):
        return struct.unpack_from("<" + fmt, image, offset)

    pe, = read("I", 60)
    assert image[pe:pe + 4] == b"PE\0\0"
    machine, count = read("HH", pe + 4)
    opt, = read("H", pe + 20)
    assert machine == 0x8664 and read("H", pe + 24) == (0x20b,)

    def offset(rva):
        for i in range(count):
            start, size, raw = read("III", pe + 24 + opt + i * 40 + 12)
            if start <= rva < start + size:
                return raw + rva - start
        raise ValueError("import address outside PE sections")

    directory, size = read("II", pe + 24 + 120)
    for i in range(0, size, 20):
        name, = read("I", offset(directory + i) + 12)
        if not name:
            return
        start = offset(name)
        yield image[start:image.index(b"\0", start)].lower()
    raise ValueError("unterminated import directory")


def check(compiler):
    env = dict(os.environ, PATH="")
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        subprocess.run([sys.executable, "-B", HERE.parents[1] / "tools/build-serial.py",
                        "--compiler", compiler, "--output", out, "--source",
                        "--static-host", HERE / "static_source.cf"], env=env, check=True, timeout=180)
        host = out / "cfjit-host-static.exe"
        assert list(out.iterdir()) == [host]
        imports = set(dependencies(host.read_bytes()))
        if imports != {b"kernel32.dll", b"msvcrt.dll"}:
            raise RuntimeError(f"unexpected host dependencies: {imports}")
        if os.name == "nt":
            subprocess.run([host], cwd=out, env=env, check=True, timeout=30)
            print("PASS Win64 static source execution and failed-load rollback")
        else:
            print("PASS Win64 static source imports (execution requires Windows)")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(strict=True))
