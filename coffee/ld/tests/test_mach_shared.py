"""Run with python3 test_mach_shared.py /path/to/coffee2 on any SDK host."""
import ctypes
import hashlib
import os
from pathlib import Path
import platform
import struct
import subprocess
import sys
import tempfile


def read_trie(data):
    # Independent decoder for the subset emitted by the linker.
    def uleb(i):
        value = 0
        for shift in range(0, 35, 7):
            byte = data[i]
            i += 1
            value |= (byte & 127) << shift
            if byte < 128:
                return value, i
        raise AssertionError("bad ULEB128")

    stack = [(0, b"")]
    seen = set()
    symbols = {}
    while stack:
        offset, name = stack.pop()
        assert offset not in seen
        seen.add(offset)
        size, i = uleb(offset)
        if size:
            assert data[i] == 0 and name not in symbols
            symbols[name], end = uleb(i + 1)
            assert end == i + size
            i = end
        count = data[i]
        i += 1
        first = set()
        for _ in range(count):
            end = data.index(0, i)
            assert end > i and data[i] not in first
            first.add(data[i])
            edge = data[i:end]
            target, i = uleb(end + 1)
            stack.append((target, name + edge))
    return symbols


def check(path, cpu, expected, *, imports=True):
    b = path.read_bytes()
    magic, arch, _, kind, count, size, flags = struct.unpack_from("<7I", b)
    assert (magic, arch, kind) == (0xfeedfacf, cpu, 6)
    assert not flags & 0x200000
    cmds = {}
    segs = []
    pos = 32
    for _ in range(count):
        tag, length = struct.unpack_from("<II", b, pos)
        assert length >= 8 and length % 8 == 0
        if tag == 0x19:
            segs.append(b[pos + 8:pos + 24].rstrip(bytes(1)))
        else:
            cmds[tag] = b[pos:pos + length]
        pos += length
    assert pos == 32 + size
    assert segs == ([b"__TEXT", b"__DATA", b"__LINKEDIT"] if imports else [b"__TEXT", b"__LINKEDIT"])
    assert cmds[13][24:].rstrip(bytes(1)) == b"@rpath/" + path.name.encode()
    assert 0x80000028 not in cmds and 14 not in cmds
    bind, bind_size, _, _, _, _, trie, length = struct.unpack_from("<8I", cmds[0x80000022], 16)
    if imports:
        assert bind_size > 4 and b[bind:bind + 4] == bytes((0x11, 0x51, 0x71, 0))
    else:
        assert bind == bind_size == 0
        assert struct.unpack_from("<I", cmds[11], 28)[0] == 0
    symbols = read_trie(b[trie:trie + length])
    assert set(symbols) == expected
    sym, _, strings, _ = struct.unpack_from("<4I", cmds[2], 8)
    first, n = struct.unpack_from("<II", cmds[11], 16)
    assert n == len(expected)
    for i, name in enumerate(sorted(expected), first):
        index, ty, section, _, addr = struct.unpack_from("<IBBHQ", b, sym + i * 16)
        assert (ty, section, addr) == (15, 1, symbols[name])
        assert b[strings + index:].split(bytes(1), 1)[0] == name
    sig, size = struct.unpack_from("<II", cmds[0x1d], 8)
    assert sig + size == len(b)
    assert struct.unpack_from(">Q", b, sig + 24 + 80)[0] == 0
    hashes = b"".join(hashlib.sha256(b[i:min(i + 4096, sig)]).digest()
                      for i in range(0, sig, 4096))
    assert hashes == b[sig + 128:]


def check_portable(compiler, work, target, arch, cpu, env):
    # Feed the linker a portable descriptor only. No source, main, imports or data.
    source = work / f"tiny-{target}.cf"
    source.write_text("c def price(n: int) -> int: return n + 2\n", encoding="ascii")
    portable = source.with_suffix(".cflib")
    subprocess.run([compiler, source, "--emit-lib", "--verify", "-j", "1"], check=True, env=env)
    source.unlink()
    options = ["--shared", f"--target={target}-macos", "--verify", "-j", "1"]
    subprocess.run([compiler, portable, *options], check=True, env=env)
    path = Path(str(portable) + ".dylib")
    check(path, cpu, {b"_price"}, imports=False)
    if sys.platform == "darwin" and platform.machine() == arch:
        subprocess.run(["codesign", "--verify", path], check=True)
        lib = ctypes.CDLL(str(path))
        lib.price.argtypes = [ctypes.c_int64]
        lib.price.restype = ctypes.c_int64
        assert lib.price(40) == 42

    broken = work / "truncated.cflib"
    broken.write_bytes(portable.read_bytes()[:-1])
    hidden = work / "hidden.cf"
    hidden.write_text("def hidden() -> int: return 42\n", encoding="ascii")
    (work / "parent.cfc").write_text("c def getppid() -> int(4)+:\n", encoding="ascii")
    unsupported = work / "unsupported.cf"
    unsupported.write_text("from parent import getppid of c\n"
                           "c def parent_pid() -> int: return getppid()\n", encoding="ascii")
    for invalid, diagnostic in [(broken, "invalid"), (hidden, "requires a public definition"),
                                (unsupported, "unsupported import _getppid")]:
        output = work / "rejected.dylib"
        result = subprocess.run([compiler, invalid, *options, "-o", output], env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        assert result.returncode == 1 and diagnostic in result.stdout, result.stdout
        assert not output.exists()


def run(compiler, work):
    env = dict(os.environ, PATH="")
    source = work / "prices.cf"
    names = ["price" + str(i) for i in range(40)]
    source.write_text(
        "from libc import strlen of c\n"
        "let total = 0\n"
        "def hidden_fee() -> int: return strlen(\"abc\")\n"
        "c def price(n: int) -> int:\n"
        "    total += n\n"
        "    return total + hidden_fee()\n"
        + "".join(f"c def {name}() -> int: return {i}\n" for i, name in enumerate(names)),
        encoding="ascii")
    expected = {("_" + name).encode() for name in names + ["price"]}
    for target, arch, cpu in [("x86_64", "x86_64", 0x1000007), ("aarch64", "arm64", 0x100000c)]:
        path = work / f"libprices-{target}.dylib"
        cmd = [compiler, source, "--shared", f"--target={target}-macos", "--verify", "-j", "1", "-o", path]
        subprocess.run(cmd, check=True, env=env)
        check(path, cpu, expected)
        before = path.read_bytes()
        path.unlink()
        subprocess.run(cmd, check=True, env=env)
        assert path.read_bytes() == before
        if sys.platform == "darwin" and platform.machine() == arch:
            subprocess.run(["codesign", "--verify", path], check=True)
            lib = ctypes.CDLL(str(path))
            lib.price.argtypes = [ctypes.c_int64]
            lib.price.restype = ctypes.c_int64
            assert lib.price(39) == 42 and lib.price(1) == 43
            assert lib.price1() == 1 and lib.price10() == 10
            assert not hasattr(lib, "hidden_fee")
        check_portable(compiler, work, target, arch, cpu, env)
        print(f"{target}-macos shared library passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as td:
        run(Path(sys.argv[1]).resolve(), Path(td))
