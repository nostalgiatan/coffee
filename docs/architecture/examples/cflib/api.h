/* Private experiment. Only this fixed prefix is required for ABI 1. */
#ifndef COFFEE_SCALE_PROBE_H
#define COFFEE_SCALE_PROBE_H
#include <stdint.h>

struct scale_api {
    uint32_t major;
    uint32_t bytes;
    int64_t (*apply)(int64_t);
};
typedef const struct scale_api *scale_query(uint32_t major, uint32_t bytes);
scale_query coffee_scale_query_v1;
#endif
