/* Portable child calls start with an empty registry. In-process hosts
 * explicitly register their imports through the public C API. */
#include "worker.h"

_Static_assert(sizeof(void *) == sizeof(int64_t), "portable JIT requires 64-bit pointers");

int64_t cfjit_worker_setup(cfjit_ctx ctx) {
    (void)ctx;
    return 0;
}
