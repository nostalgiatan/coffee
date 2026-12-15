#ifndef CFJIT_PORTABLE_OWNER_H
#define CFJIT_PORTABLE_OWNER_H
#include "cfjit.h"

/* For the threaded objects from portable/build.sh only. The common header
 * omits these declarations for the Windows x64 DLL. Use checked calls only.
 * Never let JIT addresses escape. Drain polls for deferred generations,
 * excluding live calls. A busy close still returns -6. */
#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
cfjit_ctx cfjit_owner_new(void);
int64_t cfjit_owner_replace(cfjit_ctx ctx, int64_t old, const void *data,
                            int64_t size, char *err, int64_t errn);
int64_t cfjit_owner_drain(cfjit_ctx ctx);
#ifdef __cplusplus
}
#endif
#endif
#endif
