"""Cross-platform binding for libcfjit/cfjit.dll. Only use Context with trusted .cflib modules."""

import ctypes as C
import os
import sys
import threading
import weakref

__all__ = [
    "CAP_ASYNC_JOBS",
    "CAP_FORK_ISOLATED",
    "CAP_OWNER",
    "CAP_SANDBOX",
    "CAP_SWAP",
    "CAP_SOURCE",
    "has_source",
    "has_prepared",
    "Prepared",
    "CAP_THREADED",
    "CAP_WORKER",
    "Context",
    "JitError",
    "caps",
    "run_i64",
    "run_void",
]

CAP_THREADED = 1 << 0
CAP_OWNER = 1 << 1
CAP_SWAP = 1 << 2
CAP_WORKER = 1 << 3
CAP_SANDBOX = 1 << 4
CAP_FORK_ISOLATED = 1 << 5
CAP_ASYNC_JOBS = 1 << 6
CAP_SOURCE = 1 << 7

if os.name == "nt":
    _LIB_NAME = "cfjit.dll"
elif sys.platform == "darwin":
    _LIB_NAME = "libcfjit.dylib"
else:
    _LIB_NAME = "libcfjit.so"

_lib = C.CDLL(os.path.join(os.environ["CFJIT_LIB_DIR"], _LIB_NAME))
_i64 = C.c_int64
_vec = C.POINTER(_i64)
_err = C.POINTER(C.c_char), _i64


def _bind(name, *types):
    fn = getattr(_lib, "cfjit_" + name)
    fn.argtypes = types
    fn.restype = _i64
    return fn


_caps = _bind("caps")
_new = _bind("new")
_flags = _caps()
if _flags < 0:
    raise RuntimeError("invalid cfjit_caps result")


def _optional(name, flag, *types):
    if _flags & flag == flag and hasattr(_lib, "cfjit_" + name):
        return _bind(name, *types)
    return None


def _require(fn, name):
    if fn is None:
        raise JitError("cfjit_" + name, -8, "unsupported by this runtime")
    return fn



def caps():
    """Return the runtime CFJIT_CAP_* capability bitmask."""
    return _caps()


_owner_new = _optional("owner_new", CAP_OWNER)
_owner_replace = _optional("owner_replace", CAP_OWNER, _i64, _i64, C.c_void_p, _i64, *_err)
_owner_drain = _optional("owner_drain", CAP_OWNER, _i64)
_close = _bind("close", _i64)
_register = _bind("register", _i64, C.c_char_p, C.c_void_p)
_load = _bind("load", _i64, C.c_void_p, _i64, *_err)
_replace = _bind("replace", _i64, _i64, C.c_void_p, _i64, *_err)
_swap = _optional("swap", CAP_SWAP, _i64, _i64, C.c_void_p, _i64, *_err)
_unload = _bind("unload", _i64, _i64)
_call_i64 = _bind("call_i64v", _i64, C.c_char_p, _vec, _i64, _vec, *_err)
_call_void = _bind("call_void", _i64, C.c_char_p, _vec, _i64, *_err)
_map = _optional("map_i64", CAP_THREADED, _i64, C.c_char_p, _vec, _i64, _vec, _i64, *_err)
_run = _optional("run", 0, C.c_char_p, C.c_void_p, _i64, C.c_char_p,
                 _vec, _i64, _vec, _i64, _i64, _i64, *_err)
_load_source = _optional("load_source", CAP_SOURCE, _i64, C.c_void_p, _i64, *_err)
_prepare = _optional("prepare", CAP_OWNER, C.c_void_p, _i64, *_err)
_load_prepared = _optional("load_prepared", CAP_OWNER, _i64, _i64, *_err)
_prepared_release = _optional("prepared_release", CAP_OWNER, _i64)


def has_source():
    """Whether this library advertises and exports the source front end."""
    return _load_source is not None


def has_prepared():
    """Preparation requires managed owners and the entire release protocol."""
    return all(f is not None for f in (_owner_new, _prepare, _load_prepared, _prepared_release))


class JitError(RuntimeError):
    """Native failure with its original status and diagnostic."""

    def __init__(self, operation, code, diagnostic):
        self.operation = operation
        self.code = code
        self.diagnostic = diagnostic
        super().__init__(f"{operation} ({code}): {diagnostic}")


def _checked(fn, *args):
    err = C.create_string_buffer(4096)
    rc = fn(*args, err, len(err))
    if rc < 0:
        raise JitError(fn.__name__, rc, err.value.decode("utf-8", "replace"))
    return rc


def _integer(value, label="argument", low=-(1 << 63), high=(1 << 63) - 1):
    if type(value) is not int:
        raise TypeError(f"{label} must be an int")
    if not low <= value <= high:
        raise ValueError(f"{label} must be in {low}..{high}")
    return value


def _name(name):
    if type(name) is not str:
        raise TypeError("name must be a str")
    if not name or "\0" in name:
        raise ValueError("expected a nonempty name without NUL")
    return name.encode("utf-8")


def _library(data):
    # c_void_p borrows the byte string. Always pass the full binary length.
    if type(data) is not bytes:
        raise TypeError(".cflib data must be bytes")
    return data, len(data)


def _arguments(args):
    if len(args) > 8:
        raise ValueError("expected 0 to 8 i64 arguments")
    return (_i64 * len(args))(*map(_integer, args))


class Prepared:
    """One indexed runtime module shared by managed contexts. Prefer a with block."""

    def __init__(self, data):
        if not has_prepared():
            raise JitError("cfjit_prepare", -8, "missing prepared module support")
        self._key = _checked(_prepare, *_library(data))
        self._cleanup = weakref.finalize(self, _prepared_release, self._key)
        self._cleanup.atexit = False

    def _open(self):
        if not self._cleanup.alive:
            raise JitError("cfjit_load_prepared", -1, "prepared input is closed")
        return self._key

    def close(self):
        # finalize runs at most once. The runtime pins any in-flight loaders.
        rc = self._cleanup()
        if rc:
            raise JitError("cfjit_prepared_release", rc, "cannot release prepared input")

    def __enter__(self):
        self._open()
        return self

    def __exit__(self, *exc):
        self.close()


class Context:
    """A persistent in-process JIT for trusted code. Prefer 'with Context()'."""

    def __init__(self):
        self._initialize(_new)

    @classmethod
    def owner_new(cls):
        """Create a managed context. No module address may escape a checked call."""
        ctx = cls.__new__(cls)
        ctx._initialize(_require(_owner_new, "owner_new"))
        return ctx

    def _initialize(self, create):
        self._close_lock = threading.Lock()
        self._callbacks = []
        self._handle = create()
        if not self._handle:
            raise JitError(create.__name__, 0, "context capacity or handles exhausted")
        self._cleanup = weakref.finalize(self, _close, self._handle)
        self._cleanup.atexit = False  # Never rely on calling C during shutdown.

    def _open(self):
        handle = self._handle
        if not handle:
            raise JitError("context", -1, "context is closed")
        return handle

    def __enter__(self):
        self._open()
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        # Serialize closes only. The native registry pins active calls and
        # rejects stale handles, which it never reuses.
        with self._close_lock:
            if not self._handle:
                return
            rc = _close(self._handle)
            if rc:
                raise JitError("cfjit_close", rc, "context busy" if rc == -6 else "invalid context")
            self._handle = 0
            self._callbacks.clear()
            self._cleanup.detach()

    def register(self, name, fn, arity=1):
        """Register a single-threaded host callback i64(i64 * arity).

        Retains the ctypes trampoline until close() succeeds. Intentionally
        does not expose register_parallel due to the Python GIL and reentrancy.
        """
        if not callable(fn):
            raise TypeError("callback must be callable")
        arity = _integer(arity, "arity", 0, 8)
        cb_type = C.CFUNCTYPE(_i64, *([_i64] * arity))
        cb = cb_type(fn)
        rc = _register(self._open(), _name(name), C.cast(cb, C.c_void_p))
        if rc:
            raise JitError("cfjit_register", rc, "failed to register host callback")
        self._callbacks.append(cb)

    def load(self, data):
        """Load a trusted .cflib and return its module handle."""
        return _checked(_load, self._open(), *_library(data))

    def load_source(self, source):
        """Compile one trusted self-contained str or bytes unit inside the host."""
        handle = self._open()
        if type(source) is str:
            source = source.encode("utf-8")
        if type(source) is not bytes:
            raise TypeError("source must be str or bytes")
        return _checked(_require(_load_source, "load_source"), handle, source, len(source))

    def load_prepared(self, prepared):
        """Load an independent instance. The preparation may be closed afterwards."""
        if not isinstance(prepared, Prepared):
            raise TypeError("expected Prepared")
        return _checked(_require(_load_prepared, "load_prepared"), self._open(), prepared._open())

    def replace(self, module, data):
        """Return a new handle. The retired module still needs unloading."""
        return _checked(_replace, self._open(), _integer(module, "module"), *_library(data))

    def owner_replace(self, module, data):
        """Publish in a managed context. The last checked return frees the old module."""
        return _checked(_require(_owner_replace, "owner_replace"), self._open(), _integer(module, "module"), *_library(data))

    def owner_drain(self):
        """Poll once. Pending publication or deferred reclamation reports -6."""
        rc = _require(_owner_drain, "owner_drain")(self._open())
        if rc:
            why = "publication or reclamation pending" if rc == -6 else "expected a managed context"
            raise JitError("cfjit_owner_drain", rc, why)

    def swap(self, module, data):
        """Replace and reclaim at an idle point. Busy contexts report -6."""
        return _checked(_require(_swap, "swap"), self._open(), _integer(module, "module"), *_library(data))

    def unload(self, module):
        rc = _unload(self._open(), _integer(module, "module"))
        if rc:
            why = "busy or still imported" if rc == -2 else "invalid context or module"
            raise JitError("cfjit_unload", rc, why)

    def call_i64(self, name, *args):
        out = _i64()
        _checked(_call_i64, self._open(), _name(name), _arguments(args), len(args), C.byref(out))
        return out.value

    def call_void(self, name, *args):
        _checked(_call_void, self._open(), _name(name), _arguments(args), len(args))

    def map_i64(self, name, inputs, workers=1):
        """Apply a pure i64(i64) export and return a new list in input order."""
        handle = self._open()
        workers = _integer(workers, "workers", 1, 16)
        values = tuple(map(_integer, inputs))
        if not values:
            raise ValueError("map requires at least one input")
        vector = _i64 * len(values)
        out = vector()
        _checked(_require(_map, "map_i64"), handle, _name(name), vector(*values), len(values), out, workers)
        return out[:]


def _invoke(data, name, args, out, mode, timeout_ms, heap_mb, exe):
    if type(mode) is not str or mode not in ("worker", "sandbox"):
        raise ValueError("mode must be 'worker' or 'sandbox'")
    sandbox = mode == "sandbox"
    _integer(timeout_ms, "timeout_ms", 0, 2147483647)
    _integer(heap_mb, "heap_mb", 0, 4096 if sandbox else 0)
    if _run is None or not _flags & (CAP_SANDBOX if sandbox else CAP_WORKER):
        raise NotImplementedError(f"runtime does not provide {mode} execution")
    path = os.fsencode(os.environ["CFJIT_BIN"] if exe is None else exe)
    if not path or b"\0" in path:
        raise ValueError("expected a nonempty executable path without NUL")
    _checked(_run, path, *_library(data), _name(name), _arguments(args), len(args),
             out, int(sandbox), timeout_ms, heap_mb)


def run_i64(data, name, *args, mode, timeout_ms=0, heap_mb=0, exe=None):
    """Load and call in a fresh worker or sandbox. The mode is mandatory."""
    out = _i64()
    _invoke(data, name, args, C.byref(out), mode, timeout_ms, heap_mb, exe)
    return out.value


def run_void(data, name, *args, mode, timeout_ms=0, heap_mb=0, exe=None):
    """Like run_i64, with a checked void return."""
    _invoke(data, name, args, None, mode, timeout_ms, heap_mb, exe)
