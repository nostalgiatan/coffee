#ifndef CFJIT_SOURCE_H
#define CFJIT_SOURCE_H

#include "cfjit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Optional Win64 serial DLL extension. Check CFJIT_CAP_SOURCE before lookup.
 * Serialize all calls across contexts. A trusted, self-contained Coffee unit
 * (1..1048576 bytes, without NUL) is borrowed only during this call. Use a
 * separate diagnostic buffer, or NULL and zero. Returns a positive module
 * handle, -101 for a front-end error, or a cfjit_load error. */
int64_t cfjit_load_source(int64_t ctx, const void *source, int64_t len,
                          char *err, int64_t errn);

#ifdef __cplusplus
}
#endif
#endif
