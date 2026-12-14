#include "cf_embed.h"
#include <stdio.h>

int main(void) {
    for (int64_t i = 0; i < 1024; ++i) {
        const int64_t wide = INT64_C(4294967296) + i;
        int64_t result = 0;

        /* Exact binary fractions and a fifth argument wider than Win64 long. */
        if (cf_dot3(3, 1.5, -7, 0.25, wide, -2.0) != 2.75 - 2.0 * wide)
            return 1;
        if (cf_clamp_i64(INT64_MAX, -wide, wide, &result) != CF_OK || result != wide)
            return 2;
        if (cf_clamp_i64(0, wide, -wide, &result) != CF_INVALID_RANGE || result != wide)
            return 3;
        if (cf_clamp_i64(0, -wide, wide, NULL) != CF_NULL_RESULT)
            return 4;
        if (cf_clamp_i64(INT64_MIN, -wide, wide, &result) != CF_OK || result != -wide)
            return 5;
        if (cf_clamp_i64(i, -wide, wide, &result) != CF_OK || result != i)
            return 6;
    }
    puts("cf_embed ok");
    return 0;
}
