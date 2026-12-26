/* DLL only. No locks, callbacks, waits or worker teardown under loader lock.
 * The host must finish all calls and close contexts before FreeLibrary. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern void cfjit_release_globals(void);

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    (void)module;
    if (reason == DLL_PROCESS_DETACH && reserved == NULL)
        cfjit_release_globals();
    return TRUE;
}
