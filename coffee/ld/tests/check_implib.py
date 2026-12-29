"""Inspect the cfld import archive, then optionally link an independent consumer."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def run(*args, fail=False, clean=False):
    env = dict(os.environ, PATH="") if clean else None
    result = subprocess.run(args, env=env, timeout=90, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT)
    if result.returncode not in ((1, 2) if fail else (0,)):
        raise RuntimeError(f"{args}: {result.returncode} {result.stdout!r}")


def check_archive(path, dll, exports):
    data = path.read_bytes()
    assert data[:8] == b"!<arch>\n"
    members = {}
    pos = 8
    while pos < len(data):
        header = data[pos:pos+60]
        assert len(header) == 60 and header[58:] == b"`\n"
        assert int(header[16:28]) == int(header[28:34]) == int(header[34:40]) == 0
        size = int(header[48:58])
        body = data[pos+60:pos+60+size]
        assert len(body) == size
        members[pos] = (header[:16].rstrip(), body)
        pos += 60 + size
        if pos % 2:
            assert data[pos:pos+1] == b"\n"
            pos += 1
    assert pos == len(data)
    name, directory = members.pop(8)
    assert name == b"/"
    count, = struct.unpack_from(">I", directory)
    assert count == 3 + 2 * len(exports)
    offsets = struct.unpack_from(f">{count}I", directory, 4)
    names = directory[4 + count * 4:].split(b"\0")
    assert len(names) == count + 1 and not names[-1]
    table = dict(zip(names[:-1], offsets))
    if len(dll) > 15:
        assert members.pop(min(members)) == (b"//", dll + b"/\n")
    assert set(offsets) == set(members) and len(members) == len(exports) + 3
    assert len(table) == count
    for sym in [b"__IMPORT_DESCRIPTOR_" + dll[:-4], b"__NULL_IMPORT_DESCRIPTOR",
                b"\x7f" + dll[:-4] + b"_NULL_THUNK_DATA"]:
        assert members[table[sym]][1][:2] == b"\x64\x86"
    for sym, ordinal in exports:
        assert table[sym] == table[b"__imp_" + sym]
        member, body = members[table[sym]]
        assert member == (dll + b"/" if len(dll) <= 15 else b"/0")
        assert struct.unpack_from("<HHHHIIHH", body) == (
            0, 65535, 0, 0x8664, 0, len(body) - 20, ordinal, 4)
        assert body[20:] == sym + b"\0" + dll + b"\0"


def consume(msvc, mingw):
    # Cover both a direct function reference and the IAT symbol. Exports
    # appear in a different order in the compiler-generated test DLL.
    Path("consumer.c").write_text(
        "extern int add(int, int);\n"
        "__declspec(dllimport) int twice(int);\n"
        "int main(void) { return add(2, twice(20)) != 42; }\n", encoding="ascii")
    if msvc:
        Path("provider.c").write_text(
            "__declspec(dllexport) int twice(int n) { return 2*n; }\n"
            "__declspec(dllexport) int add(int x, int y) { return x+y; }\n",
            encoding="ascii")
        run("cl.exe", "/nologo", "/LD", "provider.c", "/link",
            "/out:coffee_ar_test_provider.dll", "/implib:ignored.lib")
        run("cl.exe", "/nologo", "consumer.c", "consumer.lib", "/Fe:probe.exe")
        run(Path("probe.exe").resolve())
    if mingw:
        run("x86_64-w64-mingw32-gcc", "consumer.c", "consumer.lib", "-o", "gnu.exe")
        info = subprocess.check_output(["x86_64-w64-mingw32-objdump", "-p", "gnu.exe"],
                                       timeout=30)
        assert b"DLL Name: coffee_ar_test_provider.dll" in info
        for sym in (b"add", b"twice"):
            assert re.search(rb"\s" + sym + rb"\s*$", info, re.M)


def check(tool, spec, msvc, mingw):
    def emit(dll, src, path, fail=False):
        run(tool, "--implib", dll, src, "-o", path, fail=fail, clean=True)

    exports = [(n, int(i)) for n, i in re.findall(
        rb"^\s*(\w+)\s+@(\d+)", spec.read_bytes(), re.M)]
    assert exports
    path = Path("cfjit.lib")
    emit("cfjit.dll", spec, path)
    check_archive(path, b"cfjit.dll", exports)
    emit("cfjit.dll", spec, "again.lib")
    assert path.read_bytes() == Path("again.lib").read_bytes()

    name = "coffee_ar_test_provider.dll"
    config = Path("input.def")
    config.write_bytes(f"LIBRARY {name}\r\nEXPORTS\r\nadd @7 ; gap\r\ntwice @65535".encode())
    lib = Path("consumer.lib")
    emit(name, config, lib)
    check_archive(lib, name.encode(), [(b"add", 7), (b"twice", 65535)])
    consume(msvc, mingw)
    saved = lib.read_bytes()
    emit("other.dll", config, lib, fail=True)
    for invalid in ("", "bad @0", "bad @65536", "bad @1\nbad @2",
                    "one @1\ntwo @1", "one @1\n__imp_one @2", "__NULL_IMPORT_DESCRIPTOR @7",
                    "bad=alias @1", "bad @1 DATA", "bad\0name @4", "a @1 NONAME"):
        config.write_bytes(f"LIBRARY {name}\nEXPORTS\n{invalid}\n".encode())
        emit(name, config, lib, fail=True)
    assert lib.read_bytes() == saved
    print(f"PASS cfld AMD64 import archive, {len(exports)} SDK exports, "
          f"MSVC={msvc}, MinGW={mingw}")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Use Python assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", type=Path)
    parser.add_argument("--msvc", action="store_true")
    parser.add_argument("--mingw", action="store_true")
    args = parser.parse_args()
    spec = Path(__file__).resolve().parents[2] / "jit/windows/cfjit.def"
    original = Path.cwd()
    with tempfile.TemporaryDirectory(prefix="Coffee ar ") as work:
        tool = args.tool.resolve(strict=True)
        try:
            os.chdir(work)
            check(tool, spec, args.msvc, args.mingw)
        finally:
            os.chdir(original)
