"""Python 3 example for trusted local builds of libtea ABI 1. No callbacks."""
from ctypes import CDLL, c_int64 as I, c_void_p as P, create_string_buffer
from pathlib import Path
from typing import NamedTuple


class Diagnostic(NamedTuple):
    code: int
    start: int
    end: int


class Token(NamedTuple):
    kind: int
    start: int
    end: int
    line: int
    column: int


class Node(NamedTuple):
    kind: int
    start: int
    end: int
    child: int
    next: int
    link_a: int
    link_b: int
    link_c: int


def _records(fn, record):
    row = I * len(record._fields)

    def read(data):
        args = _span(data)
        count = _checked(fn(*args, None, 0))
        if not count:
            return []
        records = (row * count)()
        if fn(*args, records, count) != count:
            raise RuntimeError("inconsistent record count")
        return [record(*r) for r in records]
    return read


def _span(data):
    if not isinstance(data, bytes):
        raise TypeError("expected bytes")
    return data, len(data)


def _checked(value):
    if value < 0:
        raise ValueError("invalid argument" if value == -1 else "input rejected", value)
    return value


def _result(fn, *args):
    size = _checked(fn(*args, None, 0))
    if not size:
        return b""
    buf = create_string_buffer(size)
    if fn(*args, buf, size) != size:
        raise RuntimeError("inconsistent result length")
    return buf.raw


class Tea:
    """Only methods supported by this build are attached. Use serially."""
    def __init__(self, path):
        self._lib = CDLL(str(Path(path).resolve(strict=True)))

        def bind(name, *types):
            fn = getattr(self._lib, "tea_" + name)
            fn.argtypes, fn.restype = types, I
            return fn

        if bind("abi_version")() != 1:
            raise RuntimeError("unsupported libtea ABI")
        self.capabilities = _checked(bind("capabilities")())
        if self.capabilities & 1:
            check = bind("fmt_check", P, I)
            fmt = bind("fmt", P, I, P, I)
            self.needs_format = lambda data: bool(_checked(check(*_span(data))))
            self.format = lambda data: _result(fmt, *_span(data))
        if self.capabilities & 2:
            self.syntax = _records(bind("syntax", P, I, P, I), Diagnostic)
        if self.capabilities & 32:
            self.tokens = _records(bind("tokens", P, I, P, I), Token)
        if self.capabilities & 64:
            self.nodes = _records(bind("nodes", P, I, P, I), Node)
        if self.capabilities & 4:
            init = bind("init_file", P, I, I, P, I)

            def init_file(name, index):
                if index not in (0, 1, 2):
                    raise ValueError("invalid template index")
                return _result(init, *_span(name), index)
            self.init_file = init_file
        if self.capabilities & 8:
            lock = bind("lock_record", P, I, P, I, P, I)
            self.lock_record = lambda path, data: _result(lock, *_span(path), *_span(data))
        if self.capabilities & 16:
            test = bind("test_leaf", P, I)
            self.is_test_leaf = lambda name: bool(_checked(test(*_span(name))))


if __name__ == "__main__":
    import sys
    tea = Tea(sys.argv[1])
    print("capabilities", tea.capabilities)
    if hasattr(tea, "format"):
        print(tea.format(b"let x=42\n"))
    if hasattr(tea, "syntax"):
        print(tea.syntax(b"def broken(:\n"))
    if hasattr(tea, "tokens"):
        print(tea.tokens(b"let x = 42\n"))
    if hasattr(tea, "nodes"):
        print(tea.nodes(b"let x = 42\n"))
    if hasattr(tea, "init_file"):
        print(tea.init_file(b"hello", 1))
    if hasattr(tea, "lock_record"):
        print(tea.lock_record(b"src/demo.cf", b"hello\0world"))
    if hasattr(tea, "is_test_leaf"):
        print(tea.is_test_leaf(b"test_main.cf"))
