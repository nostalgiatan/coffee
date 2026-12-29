"""Run against an extracted x64 Windows SDK. No C compiler or Python packages."""
import ctypes as ct
from ctypes import wintypes as win
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time


class Process(ct.Structure):
    _fields_ = [
        ("size", win.DWORD), ("usage", win.DWORD), ("pid", win.DWORD),
        ("heap", ct.c_size_t), ("module", win.DWORD), ("threads", win.DWORD),
        ("parent", win.DWORD), ("priority", win.LONG), ("flags", win.DWORD),
        ("exe", win.WCHAR * 260),
    ]


def bind(lib, name, result, *args):
    fn = getattr(lib, name)
    fn.argtypes = args
    fn.restype = result
    return fn


kernel = ct.WinDLL("kernel32", use_last_error=True)
snapshot = bind(kernel, "CreateToolhelp32Snapshot", win.HANDLE, win.DWORD, win.DWORD)
first = bind(kernel, "Process32FirstW", win.BOOL, win.HANDLE, ct.POINTER(Process))
following = bind(kernel, "Process32NextW", win.BOOL, win.HANDLE, ct.POINTER(Process))
open_process = bind(kernel, "OpenProcess", win.HANDLE, win.DWORD, win.BOOL, win.DWORD)
wait_process = bind(kernel, "WaitForSingleObject", win.DWORD, win.HANDLE, win.DWORD)
close_handle = bind(kernel, "CloseHandle", win.BOOL, win.HANDLE)
get_handles = bind(kernel, "GetProcessHandleCount", win.BOOL, win.HANDLE, ct.POINTER(win.DWORD))


def handle_count():
    counter = win.DWORD()
    assert get_handles(-1, ct.byref(counter))
    return counter.value


def running_workers(count):
    """Observe both process levels before cancelling, even without an RPC."""
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        snap = snapshot(2, 0)
        assert snap != win.HANDLE(-1).value
        parents = {}
        try:
            entry = Process()
            entry.size = ct.sizeof(entry)
            ok = first(snap, ct.byref(entry))
            while ok:
                if entry.exe.lower() == "cfjit.exe":
                    parents[entry.pid] = entry.parent
                ok = following(snap, ct.byref(entry))
        finally:
            assert close_handle(snap)
        outer = {pid for pid, ppid in parents.items() if ppid == os.getpid()}
        inner = {pid for pid, ppid in parents.items() if ppid in outer}
        if len(inner) == len(outer) == count:
            handles = [open_process(0x100000, False, pid) for pid in outer | inner]
            assert all(handles)
            return handles
        time.sleep(0.02)
    raise AssertionError(f"expected {count} running worker pairs, got {outer}, {inner}")


def reaped(handles):
    for handle in handles:
        assert wait_process(handle, 0) == 0, "worker survived cancellation"
        assert close_handle(handle)


def check(sdk, work):
    os.environ["TMP"] = os.environ["TEMP"] = str(work)
    lib = ct.CDLL(str(sdk / "cfjit.dll"))
    i, p, s = ct.c_int64, ct.c_void_p, ct.c_char_p
    create = bind(lib, "cfjit_new", i)
    register = bind(lib, "cfjit_register", i, i, s, p)
    load = bind(lib, "cfjit_load", i, i, p, i, p, i)
    submit = bind(lib, "cfjit_submit_i64v", i, i, s, p, i, p, i)
    submit_void = bind(lib, "cfjit_submit_void", i, i, s, p, i, p, i)
    wait = bind(lib, "cfjit_wait", i, i, i, p, i, p, i)
    cancel = bind(lib, "cfjit_cancel", i, i, i)
    cancel_all = bind(lib, "cfjit_cancel_all", i, i)
    close = bind(lib, "cfjit_close", i, i)
    err = ct.create_string_buffer(256)
    result = i(1234)
    out = ct.byref(result)
    src = work / "loop.cf"
    image = work / "loop.cflib"
    src.write_text("""let counter = 0
c def spin() -> void:
    while True:
        counter += 1
c def forever() -> int:
    spin()
    return counter
c def ok() -> int:
    return 42
""", encoding="utf-8")
    subprocess.run([sdk / "coffee2.exe", src, "-j", "1", "--verify", "--emit-lib=runtime",
                    "-o", image], check=True)
    ctx = create()
    data = image.read_bytes()
    assert load(ctx, data, len(data), err, len(err)) > 0, err.value
    job = submit(ctx, b"forever", None, 0, err, len(err))
    assert job > 0
    handles = running_workers(1)
    assert wait(ctx, job, None, 1, err, len(err)) == -1
    assert wait(ctx, job, out, -1, err, len(err)) == -1
    assert close(ctx) == -6
    time.sleep(0.1)
    start = time.monotonic()
    assert wait(ctx, job, out, 80, err, len(err)) == -7, err.value
    assert 0.05 < time.monotonic() - start < 10, "deadline must begin at wait"
    assert result.value == 1234 and b"timed out" in err.value
    reaped(handles)
    assert cancel(ctx, job) == -1
    before = handle_count()
    for n in (1, 3):
        jobs = [submit_void(ctx, b"spin", None, 0, err, len(err)) for _ in range(n)]
        assert all(j > 0 for j in jobs)
        handles = running_workers(n)
        assert (cancel(ctx, jobs[0]) if n == 1 else cancel_all(ctx)) == 0
        reaped(handles)
        assert all(wait(ctx, j, None, 0, err, len(err)) == -1 for j in jobs)
    for _ in range(16):
        j = submit_void(ctx, b"spin", None, 0, err, len(err))
        assert j > 0 and cancel(ctx, j) == 0
    assert handle_count() <= before, "leaked job, process, thread or event handle"
    job = submit(ctx, b"ok", None, 0, err, len(err))
    assert wait(ctx, job, out, 0, err, len(err)) == 0 and result.value == 42
    assert close(ctx) == 0

    entered, resume, finished = threading.Event(), threading.Event(), threading.Event()

    @ct.CFUNCTYPE(i, *([i] * 8))
    def callback(value, *_):
        entered.set()
        if resume.wait(15):
            finished.set()
        return value

    ctx = create()
    assert register(ctx, b"host_scale", callback) == 0
    data = (sdk / "first.cflib").read_bytes()
    assert load(ctx, data, len(data), err, len(err)) > 0, err.value
    job = submit(ctx, b"compute", out, 1, err, len(err))
    assert job > 0 and entered.wait(15)
    handles = running_workers(1)
    statuses = []
    waiter = threading.Thread(target=lambda: statuses.append(wait(ctx, job, out, 10, err, len(err))))
    waiter.start()
    try:
        time.sleep(0.2)
        assert close(ctx) == -6 and waiter.is_alive()
    finally:
        resume.set()
    waiter.join(10)
    assert finished.is_set() and statuses == [-7] and result.value == 42
    reaped(handles)
    assert close(ctx) == 0
    assert not list(work.glob("cfjit-w-*")), "worker scratch directory survived"
    print("PASS asynchronous timeout, cancellation, process trees, callback lifetime and handles")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with Python assertions enabled")
    kit = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 2:
        with tempfile.TemporaryDirectory() as tmp:
            subprocess.run([sys.executable, "-B", Path(__file__).resolve(), kit, tmp],
                           timeout=120, check=True)
    else:
        check(kit, Path(sys.argv[2]))
