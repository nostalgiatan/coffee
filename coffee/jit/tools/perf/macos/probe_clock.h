/* Darwin's CLOCK_MONOTONIC can round short calls to a whole microsecond.
 * Include before system headers in each single-threaded measurement driver. */
#ifndef COFFEE_PERF_PROBE_CLOCK_H
#define COFFEE_PERF_PROBE_CLOCK_H
#define _DARWIN_C_SOURCE 1
#define _POSIX_C_SOURCE 200809L
#include <mach/kern_return.h>
#include <mach/mach_time.h>
#include <stdint.h>
#include <time.h>

static int probe_clock(clockid_t id, struct timespec *out) {
    static mach_timebase_info_data_t scale;
    uint64_t ticks = mach_absolute_time();
    if (id != CLOCK_MONOTONIC) return -1;
    if (!scale.denom && (mach_timebase_info(&scale) != KERN_SUCCESS ||
                         !scale.numer || !scale.denom)) return -1;
    /* Use the same integer conversion as the parent, even at long uptimes. */
    uint64_t ns = (__uint128_t)ticks * scale.numer / scale.denom;
    out->tv_sec = ns / 1000000000;
    out->tv_nsec = ns % 1000000000;
    return 0;
}

#endif
