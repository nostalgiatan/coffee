/* Explicitly route Coffee's POSIX names before oldnames.lib is searched.
   Keep CRT headers with legacy declarations out of this translation unit. */
#include <stddef.h>
#include <stdint.h>

extern int __wrap_open(const char *, int, ...);
extern int __wrap_read(int, void *, size_t);
extern int __wrap_write(int, const void *, size_t);
extern int __wrap_access(const char *, int);
extern char *__wrap_getcwd(char *, size_t);

int cf_arm_open(const char *path, int64_t flags, void *mode) {
    return __wrap_open(path, (int)flags, (int)(intptr_t)mode);
}

int read(int fd, void *data, size_t count) {
    return __wrap_read(fd, data, count);
}

/* For cflsp, __wrap_write is the Coffee diagnostic capture hook. */
int write(int fd, const void *data, size_t count) {
    return __wrap_write(fd, data, count);
}

int access(const char *path, int mode) {
    return __wrap_access(path, mode);
}

char *getcwd(char *buf, size_t size) {
    return __wrap_getcwd(buf, size);
}

/* stage_time.cf requests monotonic time as two machine words. */
__declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);
int clock_gettime(int clock_id, int64_t *ts) {
    if (clock_id != 1 || !ts) return -1;
    uint64_t ms = GetTickCount64();
    ts[0] = (int64_t)(ms / 1000);
    ts[1] = (int64_t)(ms % 1000) * 1000000;
    return 0;
}
