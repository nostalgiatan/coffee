"""Build and exercise libtea against the current checkout, without a C compiler."""
import argparse
from contextlib import nullcontext
import ctypes as c
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
TEA = ROOT / "coffee/tea"
LIB = TEA / "lib"
FEATURES = {
    "fmt": ("tea_fmt_check", "tea_fmt"),
    "syntax": ("tea_syntax",),
    "init": ("tea_init_file",),
    "lock-record": ("tea_lock_record",),
    "test-filter": ("tea_test_leaf",),
    "tokens": ("tea_tokens",),
    "nodes": ("tea_nodes",),
}
ALL = (1 << len(FEATURES)) - 1
I, P = c.c_int64, c.c_void_p


def exercise(path, mask):
    lib = c.CDLL(str(path))

    def bind(name, *args):
        function = getattr(lib, name)
        function.argtypes = args
        function.restype = I
        return function

    assert bind("tea_abi_version")() == 1
    assert bind("tea_capabilities")() == mask
    for i, names in enumerate(FEATURES.values()):
        for name in names:
            assert hasattr(lib, name) == bool(mask & (1 << i)), name

    def output(fn, *args):
        size = fn(*args, None, 0)
        assert size > 0
        assert fn(*args, None, size) == -1
        assert fn(*args, None, -1) == -1
        buf = c.create_string_buffer(b"!" * size, size)
        assert fn(*args, buf, size - 1) == size
        assert buf.raw == b"!" * size
        assert fn(*args, buf, size) == size
        return buf.raw

    if mask & 1:
        check = bind("tea_fmt_check", P, I)
        fmt = bind("tea_fmt", P, I, P, I)
        source = "let x=42  # café\r\n".encode()
        assert check(source, len(source)) == 1
        result = output(fmt, source, len(source))
        assert result == source.replace(b"=", b" = ")
        assert check(result, len(result)) == 0
        assert check(None, 0) == 0
        assert check(None, 1) == check(b"", -1) == check(b"", 1048577) == -1
        assert check(b"(", 1) == check(b"\0", 1) == -2
        assert fmt(b"(", 1, None, 0) == -2
    if mask & 2:
        syntax = bind("tea_syntax", P, I, P, I)
        bad = b"def broken(:\n"
        count = syntax(bad, len(bad), None, 0)
        assert 1 < count < 256
        records = (I * (3 * count))()
        records[0] = -1
        assert syntax(bad, len(bad), records, count - 1) == count
        assert records[0] == -1
        assert syntax(bad, len(bad), records, count) == count
        for code, start, end in zip(records[::3], records[1::3], records[2::3]):
            assert code >= 0 and 0 <= start <= end <= len(bad)
        assert syntax(None, 0, None, 0) == 0
        assert syntax(None, 1, None, 0) == -1
        assert syntax(bad, len(bad), None, count) == -1
    if mask & 4:
        init = bind("tea_init_file", P, I, I, P, I)
        assert init(b"../", 3, 0, None, 0) == -2
        assert init(b"demo", 4, 3, None, 0) == -1
        if sys.platform == "win32":
            assert init(b"con", 3, 0, None, 0) == -2
        manifest, main, test = (output(init, b"demo", 4, i) for i in range(3))
        assert b'name = "demo"' in manifest and b"def main(" in main and b"greeting" in test
        if mask & 2:
            for text in (main, test):
                assert syntax(text, len(text), None, 0) == 0
    if mask & 8:
        lock = bind("tea_lock_record", P, I, P, I, P, I)
        assert lock(b"a\nb", 3, None, 0, None, 0) == -2
        for payload in (b"", b"abc\0\xff"):
            line = output(lock, b"src/a.cf", 8, payload, len(payload))
            assert line == hashlib.sha256(payload).hexdigest().encode() + b" source src/a.cf\n"
    if mask & 16:
        leaf = bind("tea_test_leaf", P, I)
        assert leaf(b"sample.cf", 9) == 1
        assert leaf(b".x.cf", 5) == leaf(b"x.cfc", 5) == 0
        assert leaf(b"../a.cf", 7) == leaf(b"a\\x.cf", 6) == -2
    if mask & (32 | 64):
        sys.path.insert(0, str(LIB / "examples"))
        from tea_host import Tea
        host = Tea(path)
        assert hasattr(host, "tokens") == bool(mask & 32)
        assert hasattr(host, "nodes") == bool(mask & 64)
        source = "# café\r\ndef add(x: int) -> int:\r\n    return x+1\r\n".encode()

        def check_table(name, width):
            table = bind(name, P, I, P, I)
            assert table(None, 0, None, 0) == 1
            assert table(None, 1, None, 0) == table(b"", -1, None, 0) == -1
            assert table(b"", 1048577, None, 0) == -1
            count = table(source, len(source), None, 0)
            assert 1 < count < 256
            assert table(source, len(source), None, count) == -1
            assert table(source, len(source), None, -1) == -1
            buf = c.create_string_buffer(b"!" * (count * width + 1))
            before = buf.raw
            assert table(source, len(source), buf, count - 1) == count
            assert buf.raw == before
            assert table(source, len(source), buf, count) == count
            assert buf.raw[count * width:] == before[count * width:]

        if mask & 32:
            check_table("tea_tokens", 40)
            tokens = host.tokens(source)
            assert tokens[0] == (12, 9, 12, 2, 1)
            assert tokens[-1][:3] == (0, len(source), len(source))
            assert host.tokens(b"a\0b")[1][:3] == (1, 1, 2)
            assert all(0 <= t.start <= t.end <= len(source) for t in tokens)
        if mask & 64:
            check_table("tea_nodes", 64)
            for data in (b"", b"def broken(:\n", b"a\0b", source):
                nodes = host.nodes(data)
                assert nodes[0][:3] == (0, 0, len(data))
                for node in nodes:
                    assert 0 <= node.start <= node.end <= len(data)
                    assert all(-1 <= link < len(nodes) for link in node[3:])
            fn = nodes[nodes[0].child]
            assert fn.kind == 2 and fn.link_a == -1
            block = nodes[fn.link_c]
            expr = nodes[nodes[block.child].link_a]
            assert expr.kind == 35 and source[expr.start:expr.end] == b"x+1"
            assert nodes[expr.link_a].kind == 33 and nodes[expr.link_b].kind == 27
        if mask & 2:
            assert not host.syntax(source) and host.syntax(b"def broken(:\n")
    print(f"libtea mask={mask} bytes={path.stat().st_size}")


def check_project(tea, compiler, root, filename):
    # Preserve the real manifest and relative paths. Never replace a user's
    # target/build library or use a lockfile from the working tree.
    for rel in ("coffee/tea/src", "coffee/tea/lib/src", "coffee/ir/src",
                "coffee/parser/src", "coffee/lexer/src", "library/std/src"):
        shutil.copytree(ROOT / rel, root / rel)
    for rel in ("coffee/tea/lib/coffee.toml", "library/std/coffee.toml"):
        shutil.copyfile(ROOT / rel, root / rel)
    project = root / "coffee/tea/lib"
    image = project / "target/build" / filename
    cmd = [tea, "build", "--native-lib"]
    if sys.platform != "win32" or compiler.parent != tea.parent:
        cmd.extend(["--compiler", compiler])
    for args, mask in (([], 3), (["--features", "all"], ALL),
                       (["--no-default-features"], 0),
                       (["--no-default-features", "--features", "frontend"], 98),
                       (["--no-default-features", "--features", "fmt"], 1)):
        subprocess.run(cmd + args, cwd=project, check=True, timeout=120)
        subprocess.run([sys.executable, "-B", Path(__file__).resolve(), "--probe",
                        image, str(mask)], cwd=project, check=True, timeout=60)
    previous = image.read_bytes()
    for args in (["--features", "missing"], ["--lib"], ["--debug"], ["--shared"]):
        result = subprocess.run(cmd + args, cwd=project, capture_output=True, timeout=60)
        assert result.returncode in (1, 2) and image.read_bytes() == previous, args
    # A compiler failure must never replace the current library.
    (project / "src/libtea.cf").write_text("def broken(:\n", encoding="ascii")
    result = subprocess.run(cmd, cwd=project, capture_output=True, timeout=60)
    assert result.returncode == 1 and image.read_bytes() == previous


def main():
    if not __debug__:
        raise RuntimeError("assertions must be enabled")
    if sys.argv[1:2] == ["--probe"]:
        exercise(Path(sys.argv[2]), int(sys.argv[3]))
        return
    parser = argparse.ArgumentParser()
    parser.add_argument("compiler", type=Path)
    parser.add_argument("--matrix", action="store_true")
    parser.add_argument("--tea", type=Path, help="also exercise tea build --native-lib")
    parser.add_argument("--target", help="cross-build only (requires --output)")
    parser.add_argument("--output", type=Path, help="keep libraries under OUTPUT/MASK")
    opts = parser.parse_args()
    if opts.tea and opts.target:
        parser.error("--tea needs a native host build")
    if opts.target and not opts.output:
        parser.error("--target requires --output")
    compiler = opts.compiler.resolve(strict=True)
    platform = opts.target.split("-")[-1] if opts.target else sys.platform
    if platform in ("win32", "windows"):
        filename = "tea.dll"
    elif platform in ("darwin", "macos"):
        filename = "libtea.dylib"
    else:
        filename = "libtea.so"
    if opts.tea:
        with tempfile.TemporaryDirectory() as tmp:
            check_project(opts.tea.resolve(strict=True), compiler, Path(tmp), filename)
    includes = [TEA / "src", ROOT / "coffee/ir/src", ROOT / "coffee/lexer/src",
                ROOT / "coffee/parser/src", ROOT / "library"]
    with (nullcontext(opts.output.resolve()) if opts.output else tempfile.TemporaryDirectory()) as tmp:
        for mask in range(1, ALL + 1) if opts.matrix else (0, 1, 32, 64, ALL):
            folder = Path(tmp) / str(mask)
            folder.mkdir(parents=True)
            target = folder / filename
            command = [compiler, LIB / "src/libtea.cf"]
            if opts.target:
                command.append("--target=" + opts.target)
            for path in includes:
                command.extend(["-I", path])
            features = ",".join(k for i, k in enumerate(FEATURES) if mask & (1 << i))
            if features:
                command.append("--features=" + features)
            command.extend(["-j", "1", "--verify", "--shared", "-o", target])
            subprocess.run(command, cwd=folder, check=True, timeout=120)
            if opts.target:
                continue
            subprocess.run([sys.executable, "-B", Path(__file__).resolve(), "--probe",
                            target, str(mask)], cwd=folder, check=True, timeout=60)


if __name__ == "__main__":
    main()
