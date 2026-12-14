#ifndef CFJIT_PORTABLE_WORKER_H
#define CFJIT_PORTABLE_WORKER_H
#include "cfjit.h"

/* Single-threaded trusted hosts only. Fault isolation, no sandbox.
 * POSIX forks a private snapshot and needs waitable SIGCHLD. Windows
 * re-executes the host, which must dispatch --worker-child before normal
 * startup. Both call the host's setup hook with a new child context. */
int64_t cfjit_worker_setup(cfjit_ctx ctx);
#ifdef _WIN32
int64_t cfjit_worker_child(int64_t mapping, int64_t size);
#endif

/* NULL out selects void. Timeout in milliseconds, 0 means unlimited.
 * 0 success, -1 invalid input, -2 entry mismatch, -3 load failure,
 * -4 early exit, -5 crash, -6 supervision failure, -7 timeout.
 * On failure out is unchanged. Only the direct child is supervised. */
int64_t cfjit_portable_run(const void *data, int64_t n, const char *name,
                           const int64_t *args, int64_t argc, int64_t *out,
                           int64_t timeout_ms);
#endif
