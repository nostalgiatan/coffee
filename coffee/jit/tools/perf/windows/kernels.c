/* Use the same workloads, result checks, input sequence and rotation as
 * Linux. Read the Windows monotonic counter without a wall-clock fallback. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <time.h>

static int monotonic(struct timespec *ts) {
    LARGE_INTEGER t, f;
    if (!QueryPerformanceFrequency(&f) || !QueryPerformanceCounter(&t)) return -1;
    ts->tv_sec = (time_t)(t.QuadPart / f.QuadPart);
    ts->tv_nsec = (long)((t.QuadPart % f.QuadPart) * 1000000000 / f.QuadPart);
    return 0;
}

#define clock_gettime(clock_id, ts) monotonic(ts)
#include "../kernels/host.c"
