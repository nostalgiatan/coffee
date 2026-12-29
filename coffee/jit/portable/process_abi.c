/* The portable worker protocol is explicit and separate. Keep unsupported
 * full-runtime entries linkable even on ARM64 targets whose Coffee backend
 * cannot yet emit all of these wide C signatures. Never execute a guest. */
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

int64_t cfjit_call_i64_isolated(cfjit_ctx ctx, const char *name, int64_t arg, int64_t *out,
                                char *err, int64_t errn) {
    (void)ctx;
    (void)name;
    (void)arg;
    (void)out;
    return unavailable(err, errn);
}

int64_t cfjit_run_i64_isolated(cfjit_ctx ctx, const void *data, int64_t n, const char *name,
                               int64_t arg, int64_t *out, char *err, int64_t errn) {
    (void)ctx;
    (void)data;
    (void)n;
    (void)name;
    (void)arg;
    (void)out;
    return unavailable(err, errn);
}

int64_t cfjit_call_i64v_isolated(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                                 int64_t *out, char *err, int64_t errn) {
    (void)ctx;
    (void)name;
    (void)args;
    (void)argc;
    (void)out;
    return unavailable(err, errn);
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

int64_t cfjit_call_void_isolated(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                                 char *err, int64_t errn) {
    (void)ctx;
    (void)name;
    (void)args;
    (void)argc;
    return unavailable(err, errn);
}

int64_t cfjit_run_void_isolated(cfjit_ctx ctx, const void *data, int64_t n, const char *name,
                                const int64_t *args, int64_t argc, char *err, int64_t errn) {
    (void)ctx;
    (void)data;
    (void)n;
    (void)name;
    (void)args;
    (void)argc;
    return unavailable(err, errn);
}

int64_t cfjit_submit_i64v(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                          char *err, int64_t errn) {
    (void)ctx;
    (void)name;
    (void)args;
    (void)argc;
    return unavailable(err, errn);
}

int64_t cfjit_submit_void(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t argc,
                          char *err, int64_t errn) {
    (void)ctx;
    (void)name;
    (void)args;
    (void)argc;
    return unavailable(err, errn);
}

int64_t cfjit_wait(cfjit_ctx ctx, int64_t job, int64_t *out, int64_t timeout_ms,
                   char *err, int64_t errn) {
    (void)ctx;
    (void)job;
    (void)out;
    (void)timeout_ms;
    return unavailable(err, errn);
}

int64_t cfjit_cancel(cfjit_ctx ctx, int64_t job) {
    (void)ctx;
    (void)job;
    return -8;
}

int64_t cfjit_cancel_all(cfjit_ctx ctx) {
    (void)ctx;
    return -8;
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
