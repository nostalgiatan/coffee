"""Sample fresh owners after closing. Run separately from timed comparisons."""
import ctypes as ct
import gc
import os
import sys
import time

I64 = ct.c_int64


def sample_windows():
    import ctypes.wintypes as wt

    class Memory(ct.Structure):
        _fields_ = [("size", wt.DWORD), ("faults", wt.DWORD)] + [
            (k, ct.c_size_t) for k in ("peak", "rss", "a", "b", "c", "d", "e", "f", "private")]

    kernel = ct.WinDLL("kernel32")
    kernel.GetCurrentProcess.restype = wt.HANDLE
    process = wt.HANDLE(kernel.GetCurrentProcess())
    handles, mem = wt.DWORD(), Memory()
    mem.size = ct.sizeof(mem)
    if not kernel.GetProcessHandleCount(process, ct.byref(handles)):
        raise ct.WinError()
    if not kernel.K32GetProcessMemoryInfo(process, ct.byref(mem), mem.size):
        raise ct.WinError()
    return dict(handles=handles.value, rss=mem.rss, peak_rss=mem.peak, private=mem.private)


def sample_unix():
    import resource

    peak = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    if sys.platform == "darwin":
        return dict(fds=len(os.listdir("/dev/fd")), peak_rss=peak)
    # Linux glibc 2.33+. uordblks includes allocator caches in this process.
    class Heap(ct.Structure):
        _fields_ = [("fields", ct.c_size_t * 10)]

    libc = ct.CDLL(None)
    libc.mallinfo2.restype = Heap
    with open("/proc/self/statm", encoding="ascii") as f:
        rss = int(f.read().split()[1]) * os.sysconf("SC_PAGE_SIZE")
    with open("/proc/thread-self/children", encoding="ascii") as f:
        if f.read().strip():
            raise RuntimeError("unexpected child after close")
    return dict(fds=len(os.listdir("/proc/self/fd")), rss=rss, peak_rss=peak * 1024,
                heap=libc.mallinfo2().fields[7], threads=len(os.listdir("/proc/self/task")))


def lifecycle(lib, image, size, width, name, checked):
    # Same number of loads, early returns and immediate closes on both sides.
    snapshots = []
    read = sample_windows if os.name == "nt" else sample_unix
    error = ct.create_string_buffer(256)
    x, out = I64(41), I64()
    read()
    start = time.process_time_ns()
    for i in range(-32, 512):
        h = lib.create()
        if h <= 0:
            raise RuntimeError("context exhaustion")
        try:
            module = lib.load(h, image, size, error, len(error))
            if module <= 0:
                raise RuntimeError(error.value)
            index = i % width
            checked(lib.named(h, name(index).encode(), ct.byref(x), 1, ct.byref(out),
                              error, len(error)), error)
            if out.value != 7 * x.value + index + 1:
                raise RuntimeError("bad lifecycle result")
        finally:
            checked(lib.close(h), error)
        if (i + 1) % 64 == 0:
            gc.collect()
            snapshots.append(dict(cycles=i + 1, cpu_ns=time.process_time_ns() - start, **read()))
    return snapshots
