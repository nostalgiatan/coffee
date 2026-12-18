/* Win32 async job table for cfjit_submit_i64v, cfjit_submit_void,
 * cfjit_wait, cfjit_cancel and cfjit_cancel_all.
 * Runs submitted calls in isolated child processes (supervised by Win32 threads).
 * Enforces 16 live jobs per context and strictly monotonic handles. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../include/cfjit.h"

enum { MAX_JOBS = 16, MAX_ARGS = 8, MAX_TIMEOUT_MS = 2147483647 };

typedef struct WinJob {
    int64_t handle;
    cfjit_ctx ctx;
    int is_void;
    char *name;
    int64_t args[MAX_ARGS];
    int64_t argc;
    int64_t result;
    int64_t status;
    char err[256];
    HANDLE thread;
    HANDLE done;
    LONG cancelled;
    struct WinJob *next;
} WinJob;

static SRWLOCK jobs_lock = SRWLOCK_INIT;
static int64_t next_job_handle = 1;
static WinJob *jobs_head = NULL;

static void copy_err(char *dst, int64_t cap, const char *src) {
    if (!dst || cap <= 0)
        return;
    size_t n = strlen(src);
    if (n >= (size_t)cap)
        n = (size_t)cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void clear_err(char *dst, int64_t cap) {
    if (dst && cap > 0)
        dst[0] = '\0';
}

static int count_ctx_jobs_locked(cfjit_ctx ctx) {
    int count = 0;
    for (WinJob *j = jobs_head; j; j = j->next)
        if (j->ctx == ctx)
            ++count;
    return count;
}

static WinJob *detach_job_locked(cfjit_ctx ctx, int64_t handle) {
    WinJob **pp = &jobs_head;
    while (*pp) {
        if ((*pp)->ctx == ctx && (*pp)->handle == handle) {
            WinJob *j = *pp;
            *pp = j->next;
            j->next = NULL;
            return j;
        }
        pp = &(*pp)->next;
    }
    return NULL;
}

static void destroy_job(WinJob *j) {
    if (j->thread)
        CloseHandle(j->thread);
    if (j->done)
        CloseHandle(j->done);
    free(j->name);
    free(j);
}

static DWORD WINAPI job_worker(void *param) {
    WinJob *j = (WinJob *)param;
    if (InterlockedCompareExchange(&j->cancelled, 0, 0) != 0) {
        j->status = -6;
        copy_err(j->err, sizeof(j->err), "job cancelled");
    } else if (j->is_void) {
        j->status = cfjit_call_void_isolated(j->ctx, j->name, j->args, j->argc,
                                    j->err, (int64_t)sizeof(j->err));
    } else {
        j->status = cfjit_call_i64v_isolated(j->ctx, j->name, j->args, j->argc,
                                    &j->result, j->err, (int64_t)sizeof(j->err));
    }
    SetEvent(j->done);
    return 0;
}

static int64_t submit_job(cfjit_ctx ctx, const char *name, const int64_t *args,
                          int64_t argc, int is_void, char *err, int64_t errn) {
    if (ctx <= 0 || !name || !*name || argc < 0 || argc > MAX_ARGS ||
        (argc > 0 && !args)) {
        copy_err(err, errn, "invalid job argument");
        return -1;
    }
    size_t nlen = strlen(name) + 1;
    WinJob *j = (WinJob *)calloc(1, sizeof(*j));
    if (!j) {
        copy_err(err, errn, "out of memory");
        return -6;
    }
    j->name = (char *)malloc(nlen);
    j->done = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!j->name || !j->done) {
        destroy_job(j);
        copy_err(err, errn, "cannot allocate job resources");
        return -6;
    }
    memcpy(j->name, name, nlen);
    j->ctx = ctx;
    j->is_void = is_void;
    j->argc = argc;
    if (argc > 0)
        memcpy(j->args, args, (size_t)argc * sizeof(int64_t));

    AcquireSRWLockExclusive(&jobs_lock);
    if (count_ctx_jobs_locked(ctx) >= MAX_JOBS) {
        ReleaseSRWLockExclusive(&jobs_lock);
        destroy_job(j);
        copy_err(err, errn, "context job table is full");
        return -6;
    }
    int64_t handle = next_job_handle++;
    j->handle = handle;
    j->thread = CreateThread(NULL, 0, job_worker, j, 0, NULL);
    if (!j->thread) {
        ReleaseSRWLockExclusive(&jobs_lock);
        destroy_job(j);
        copy_err(err, errn, "cannot create job thread");
        return -6;
    }
    j->next = jobs_head;
    jobs_head = j;
    ReleaseSRWLockExclusive(&jobs_lock);

    clear_err(err, errn);
    return handle;
}

int64_t cfjit_submit_i64v(cfjit_ctx ctx, const char *name, const int64_t *args,
                          int64_t argc, char *err, int64_t errn) {
    return submit_job(ctx, name, args, argc, 0, err, errn);
}

int64_t cfjit_submit_void(cfjit_ctx ctx, const char *name, const int64_t *args,
                          int64_t argc, char *err, int64_t errn) {
    return submit_job(ctx, name, args, argc, 1, err, errn);
}

int64_t cfjit_wait(cfjit_ctx ctx, int64_t job, int64_t *out, int64_t timeout_ms,
                   char *err, int64_t errn) {
    if (ctx <= 0 || job <= 0 || timeout_ms < 0 || timeout_ms > MAX_TIMEOUT_MS) {
        copy_err(err, errn, "invalid wait argument");
        return -1;
    }

    AcquireSRWLockExclusive(&jobs_lock);
    WinJob *j = detach_job_locked(ctx, job);
    if (!j) {
        ReleaseSRWLockExclusive(&jobs_lock);
        copy_err(err, errn, "no such job");
        return -1;
    }
    if ((!j->is_void && !out) || (j->is_void && out)) {
        /* Keep the job pending when the caller supplies the wrong result kind. */
        j->next = jobs_head;
        jobs_head = j;
        ReleaseSRWLockExclusive(&jobs_lock);
        copy_err(err, errn, "result pointer does not match job return type");
        return -1;
    }
    ReleaseSRWLockExclusive(&jobs_lock);

    DWORD wait_ms = timeout_ms == 0 ? INFINITE : (DWORD)timeout_ms;
    DWORD w = WaitForSingleObject(j->done, wait_ms);
    if (w == WAIT_TIMEOUT) {
        InterlockedExchange(&j->cancelled, 1);
        WaitForSingleObject(j->thread, INFINITE);
        destroy_job(j);
        copy_err(err, errn, "job timed out");
        return -7;
    }
    WaitForSingleObject(j->thread, INFINITE);

    int64_t rc = j->status;
    if (rc == 0) {
        if (!j->is_void)
            *out = j->result;
        clear_err(err, errn);
    } else {
        copy_err(err, errn, j->err[0] ? j->err : "job failed");
    }
    destroy_job(j);
    return rc;
}

int64_t cfjit_cancel(cfjit_ctx ctx, int64_t job) {
    if (ctx <= 0 || job <= 0)
        return -1;
    AcquireSRWLockExclusive(&jobs_lock);
    WinJob *j = detach_job_locked(ctx, job);
    ReleaseSRWLockExclusive(&jobs_lock);
    if (!j)
        return -1;
    InterlockedExchange(&j->cancelled, 1);
    WaitForSingleObject(j->thread, INFINITE);
    destroy_job(j);
    return 0;
}

int64_t cfjit_cancel_all(cfjit_ctx ctx) {
    if (ctx <= 0)
        return -1;
    WinJob *batch = NULL;
    AcquireSRWLockExclusive(&jobs_lock);
    WinJob **pp = &jobs_head;
    while (*pp) {
        if ((*pp)->ctx == ctx) {
            WinJob *j = *pp;
            *pp = j->next;
            j->next = batch;
            batch = j;
        } else {
            pp = &(*pp)->next;
        }
    }
    ReleaseSRWLockExclusive(&jobs_lock);

    while (batch) {
        WinJob *j = batch;
        batch = j->next;
        InterlockedExchange(&j->cancelled, 1);
        WaitForSingleObject(j->thread, INFINITE);
        destroy_job(j);
    }
    return 0;
}

int64_t cfjit_win_pending(cfjit_ctx ctx) {
    if (ctx <= 0)
        return 0;
    AcquireSRWLockShared(&jobs_lock);
    int count = count_ctx_jobs_locked(ctx);
    ReleaseSRWLockShared(&jobs_lock);
    return count;
}
