/* These locks must be usable before the first call to cf_init. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include "../native/lazy_dispatch.h"
#include "../native/source_diag.h"
#include "../native/f64_dispatch.h"
#include "../native/scope_dispatch.h"

static SRWLOCK registry = SRWLOCK_INIT;
static SRWLOCK codegen = SRWLOCK_INIT;
void cfjit_registry_lock(void)   { AcquireSRWLockExclusive(&registry); }
void cfjit_registry_unlock(void) { ReleaseSRWLockExclusive(&registry); }
void cfjit_codegen_lock(void)    { AcquireSRWLockExclusive(&codegen); }
void cfjit_codegen_unlock(void)  { ReleaseSRWLockExclusive(&codegen); }

extern void *cfjit_apply_range(void *);
static DWORD WINAPI run_range(void *task) {
    cfjit_apply_range(task);
    return 0;
}

int64_t cfjit_range_start(HANDLE *record, void *task) {
    *record = CreateThread(NULL, 0, run_range, task, 0, NULL);
    return *record != NULL;
}

void cfjit_range_join(HANDLE *record) {
    /* The handle is private. Keep the reservation until the worker exits. */
    if (WaitForSingleObject(*record, INFINITE) != WAIT_OBJECT_0)
        RaiseFailFastException(NULL, NULL, 0);
    CloseHandle(*record);
}
