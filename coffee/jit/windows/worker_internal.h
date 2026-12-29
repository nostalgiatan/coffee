#ifndef CFJIT_WORKER_INTERNAL_H
#define CFJIT_WORKER_INTERNAL_H

#include <windows.h>
#include "../include/cfjit.h"

/* Borrowed manual-reset event. NULL means a synchronous invocation.
 * No event handle is inherited by either worker process. */
int64_t cfjit_win_snapshot_call(cfjit_ctx ctx, const char *name,
    const int64_t *args, int64_t argc, int64_t *out, int is_void,
    HANDLE cancel, char *err, int64_t errn);

int64_t cfjit_win_invoke_worker_rpc(const char *exe, const void *data, int64_t n,
    const char *name, const int64_t *args, int64_t argc, int64_t *out,
    int is_void, int64_t mode, int64_t timeout_ms, int64_t heap_mb,
    const void *snap, int64_t snap_n, const char *const *cb_names,
    const uintptr_t *cb_fns, int64_t cb_count, HANDLE cancel,
    char *err, int64_t errn);

#endif
