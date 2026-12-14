#ifndef CF_EMBED_H
#define CF_EMBED_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

double cf_dot3(int64_t x, double wx, int64_t y, double wy, int64_t z, double wz);

enum { CF_OK = 0, CF_NULL_RESULT = -1, CF_INVALID_RANGE = -2 };

/* Write clamp(value, low, high) to caller-owned storage on success only.
   A null result takes precedence over an inverted range. */
int32_t cf_clamp_i64(int64_t value, int64_t low, int64_t high, int64_t *result);

#ifdef __cplusplus
}
#endif
#endif
