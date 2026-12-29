/* Only signatures wider than eight arguments remain here. The ARM64
 * Windows and macOS backends reject them at the public C boundary.
 * Match process_abi.cf without accessing guest inputs or results. */
#include "../include/cfjit.h"
#include <string.h>

static int64_t unavailable(char *err, int64_t n) {
    static const char message[] = "process API unavailable on this target";
    if (err && n > 0) {
        size_t len = n < (int64_t)sizeof(message) ? (size_t)n : sizeof(message);
        memcpy(err, message, len - 1);
        err[len - 1] = 0;
    }
    return -8;
}

int64_t cfjit_run_i64v_isolated(cfjit_ctx ctx, const void *data, int64_t n, const char *name,
                                const int64_t *args, int64_t argc, int64_t *out, char *err, int64_t errn) {
    (void)ctx;
    (void)data;
    (void)n;
    (void)name;
    (void)args;
    (void)argc;
    (void)out;
    return unavailable(err, errn);
}

int64_t cfjit_run(const char *exe, const void *data, int64_t n, const char *name,
                  const int64_t *args, int64_t argc, int64_t *out, int64_t mode,
                  int64_t timeout_ms, int64_t heap_mb, char *err, int64_t errn) {
    (void)exe;
    (void)data;
    (void)n;
    (void)name;
    (void)args;
    (void)argc;
    (void)out;
    (void)mode;
    (void)timeout_ms;
    (void)heap_mb;
    return unavailable(err, errn);
}

int64_t cfjit_run_i64v_worker(const char *exe, const void *data, int64_t n, const char *name,
                              const int64_t *args, int64_t argc, int64_t *out, int64_t timeout_ms,
                              char *err, int64_t errn) {
    (void)exe;
    (void)data;
    (void)n;
    (void)name;
    (void)args;
    (void)argc;
    (void)out;
    (void)timeout_ms;
    return unavailable(err, errn);
}

int64_t cfjit_run_void_worker(const char *exe, const void *data, int64_t n, const char *name,
                              const int64_t *args, int64_t argc, int64_t timeout_ms,
                              char *err, int64_t errn) {
    (void)exe;
    (void)data;
    (void)n;
    (void)name;
    (void)args;
    (void)argc;
    (void)timeout_ms;
    return unavailable(err, errn);
}
