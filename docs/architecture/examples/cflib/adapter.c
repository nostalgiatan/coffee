/* Same adapter in the host and the shared object. The function body is Coffee. */
#include "api.h"
#include <stddef.h>

extern int64_t scale(int64_t);

const struct scale_api *coffee_scale_query_v1(uint32_t major, uint32_t bytes) {
    static const struct scale_api api = {1, sizeof api, scale};
    if (major != api.major || bytes > api.bytes) return NULL;
    return &api;
}
