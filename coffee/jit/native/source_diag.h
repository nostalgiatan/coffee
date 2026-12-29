/* Compiler diagnostics must never escape to a different calling thread.
 * The host owns the error buffer only for one synchronous front-end call. */
#ifndef CFJIT_SOURCE_DIAG_H
#define CFJIT_SOURCE_DIAG_H
#include <stdint.h>
#include <string.h>
struct source_sink {
    char *data;
    int64_t capacity, used;
};
#ifdef _MSC_VER
static __declspec(thread) struct source_sink source_diag;
#else
static _Thread_local struct source_sink source_diag;
#endif
#ifdef _WIN32
#define SOURCE_PRIVATE
#else
#define SOURCE_PRIVATE __attribute__((visibility("hidden")))
#endif

SOURCE_PRIVATE void cfjit_diag_start(char *data, int64_t capacity) {
    source_diag.data = data;
    source_diag.capacity = data && capacity > 0 ? capacity : 0;
    source_diag.used = 0;
    if (source_diag.capacity) data[0] = 0;
}

SOURCE_PRIVATE int64_t cfjit_diag_end(void) {
    int64_t n = source_diag.used;
    cfjit_diag_start(NULL, 0);
    return n;
}

SOURCE_PRIVATE void cfjit_diag_write(const char *data, int64_t n) {
    int64_t left = source_diag.capacity - source_diag.used - 1;
    if (n > left) n = left;
    if (n <= 0) return;
    memcpy(source_diag.data + source_diag.used, data, (size_t)n);
    source_diag.used += n;
    source_diag.data[source_diag.used] = 0;
}

SOURCE_PRIVATE void cfjit_diag_byte(int64_t c) {
    char byte = (char)c;
    cfjit_diag_write(&byte, 1);
}
#undef SOURCE_PRIVATE
#endif
