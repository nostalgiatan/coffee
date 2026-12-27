/* The portable JIT requires a setup hook, also used in the in-process probe. */
#include "worker.h"

static int64_t scale(int64_t x) {
    return 3 * x;
}

int64_t cfjit_worker_setup(cfjit_ctx ctx) {
    return cfjit_register(ctx, "host_scale", (void *)scale);
}
