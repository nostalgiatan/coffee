/* Compiler diagnostics must never escape to a different calling thread.
 * The host owns the error buffer only for one synchronous front-end call. */
#ifndef CFJIT_SOURCE_DIAG_H
#define CFJIT_SOURCE_DIAG_H
#include <stdint.h>
/* Three words owned by say.cf: borrowed pointer, capacity, used. */
#ifdef _MSC_VER
static __declspec(thread) int64_t source_diag[3];
#else
static _Thread_local int64_t source_diag[3];
#endif
#ifdef _WIN32
#define SOURCE_PRIVATE
#else
#define SOURCE_PRIVATE __attribute__((visibility("hidden")))
#endif

SOURCE_PRIVATE int64_t *cfjit_diag_slot(void) {
    return source_diag;
}
#undef SOURCE_PRIVATE
#endif
