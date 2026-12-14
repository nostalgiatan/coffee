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
