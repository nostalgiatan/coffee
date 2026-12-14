#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
/* Compiler file helpers use Linux flag values. Keep the variadic CRT call
 * here so the Coffee ARM64 boundary has a fixed signature. */
#include <fcntl.h>
#include <stdint.h>
#ifdef _WIN32
#include <io.h>
#include <sys/stat.h>
#endif

int cf_host_open(const char *path, int64_t flags, void *mode) {
#ifdef _WIN32
    (void)mode;
    if (flags == 0) return _open(path, _O_RDONLY | _O_BINARY);
    if (flags == 577)
        return _open(path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY,
                     _S_IREAD | _S_IWRITE);
#else
    if (flags == 0) return open(path, O_RDONLY);
    if (flags == 577)
        return open(path, O_WRONLY | O_CREAT | O_TRUNC, (int)(uintptr_t)mode);
#endif
    return -1;
}

#ifndef _WIN32
#include <errno.h>
#include <time.h>

int cf_host_interrupted(void) {
    return errno == EINTR;
}

int64_t cf_host_monotonic_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return -1;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
#endif
