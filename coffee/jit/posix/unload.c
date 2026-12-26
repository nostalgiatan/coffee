/* Only libcfjit.so has an unload boundary. Keep the hook private and out
 * of static hosts, where another exit handler might still call cfjit. */
extern void cfjit_release_globals(void) __attribute__((visibility("hidden")));

__attribute__((destructor)) static void unload(void) {
    cfjit_release_globals();
}
