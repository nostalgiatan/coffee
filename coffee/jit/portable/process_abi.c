/* Kept for the macOS SDK build list. All entries live in process_abi.cf. */
#include "../include/cfjit.h"

_Static_assert(sizeof(void *) == sizeof(int64_t), "portable JIT requires 64-bit pointers");
