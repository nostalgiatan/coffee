/* Portable child calls start with an empty registry. In-process hosts
 * explicitly register their imports through the public C API. */
#include "worker.h"

int64_t cfjit_worker_setup(cfjit_ctx ctx) {
    (void)ctx;
    return 0;
}
