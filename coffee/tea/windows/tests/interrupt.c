/* Link only into tea-interrupt.exe. Stop immediately after a successful
   by-handle rename, without running any Coffee cleanup. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>

int64_t __real_tea_update_move(int64_t handle, const char *dst);

int64_t __wrap_tea_update_move(int64_t handle, const char *dst) {
    static int moves;
    int64_t ok = __real_tea_update_move(handle, dst);
    const char *stop = getenv("TEA_TEST_INTERRUPT");
    if (ok && stop && ++moves == atoi(stop)) ExitProcess(86);
    return ok;
}
