/* Private POSIX storage. The registry lock must work before cf_init runs. */
#include <pthread.h>
#ifndef CFJIT_LEGACY_OBJECT
#include "../native/lazy_dispatch.h"
#include "../native/source_diag.h"
#ifdef CFJIT_UNIT_CACHE_TOOL
#include "unit_cache.h"
#endif
#include "../native/f64_dispatch.h"
#include "../native/scope_dispatch.h"
#endif
#include <stdint.h>

static pthread_mutex_t registry = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t codegen = PTHREAD_MUTEX_INITIALIZER;

void cfjit_registry_lock(void)   { pthread_mutex_lock(&registry); }
void cfjit_registry_unlock(void) { pthread_mutex_unlock(&registry); }
void cfjit_codegen_lock(void)    { pthread_mutex_lock(&codegen); }
void cfjit_codegen_unlock(void)  { pthread_mutex_unlock(&codegen); }

/* A private entry with the pthread start signature, defined in batch.cf. */
extern void *cfjit_apply_range(void *) __attribute__((visibility("hidden")));
_Static_assert(sizeof(pthread_t) <= 16, "Coffee thread record too small");

int64_t cfjit_pthread_start(pthread_t *record, void *task) {
    return pthread_create(record, NULL, cfjit_apply_range, task);
}

void cfjit_pthread_join(pthread_t *record) {
    pthread_join(*record, NULL);
}
