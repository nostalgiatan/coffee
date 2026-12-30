/* Build with cl /O2 /std:c11 reclaim.c. Do not link the DLL into this
 * executable, as that would keep it mapped across FreeLibrary calls. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)

static SIZE_T busy_bytes(void) {
    HANDLE heap = GetProcessHeap();
    PROCESS_HEAP_ENTRY entry = {0};
    SIZE_T bytes = 0;
    CHECK(HeapLock(heap));
    while (HeapWalk(heap, &entry)) {
        if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY)
            bytes += entry.cbData;
    }
    DWORD error = GetLastError();
    CHECK(HeapUnlock(heap));
    CHECK(error == ERROR_NO_MORE_ITEMS);
    return bytes;
}

static int64_t identity(int64_t x) { return x; }

static void cycle(const char *path, int registrations) {
    HMODULE dll = LoadLibraryA(path);
    CHECK(dll && !GetProcAddress(dll, "cfjit_release_globals"));
    CHECK(!GetProcAddress(dll, "cfjit_materialize"));
    CHECK(!GetProcAddress(dll, "cfjit_dispatch_f64"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_run"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_slot"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_apply"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_apply_checked"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_wide_rows"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_f64_rows0"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_f64_rows1"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_f64_rows2"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_f64_rows3"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_f64_rows4"));
    CHECK(!GetProcAddress(dll, "cfjit_scope_invalidate"));
    int64_t (*create)(void) = (void *)GetProcAddress(dll, "cfjit_owner_new");
    int64_t (*load_source)(int64_t, const void *, int64_t, char *, int64_t) =
        (void *)GetProcAddress(dll, "cfjit_load_source");
    if (load_source) create = (void *)GetProcAddress(dll, "cfjit_new");
    int64_t (*offer)(int64_t, const char *, void *) =
        (void *)GetProcAddress(dll, "cfjit_register");
    int64_t (*close_ctx)(int64_t) = (void *)GetProcAddress(dll, "cfjit_close");
    CHECK(create && offer && close_ctx);
    int64_t prev = 0;
    for (int i = 0; i < registrations; ++i) {
        int64_t ctx = create();
        CHECK(ctx > prev && !offer(ctx, "identity", (void *)identity));
        if (load_source && i == 0) {
            static const char src[] = "c def answer() -> int: return 42\n";
            CHECK(load_source(ctx, "?", 1, NULL, 0) == -101);
            CHECK(load_source(ctx, src, sizeof(src) - 1, NULL, 0) > 0);
        }
        CHECK(!close_ctx(ctx) && close_ctx(ctx) == -1);
        prev = ctx;
    }
    CHECK(FreeLibrary(dll));
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    cycle(argv[1], 0); /* Unload before first context. */
    for (int i = 0; i < 32; ++i) cycle(argv[1], 32);
    SIZE_T before = busy_bytes();
    for (int i = 0; i < 256; ++i) cycle(argv[1], 32);
    SIZE_T after = busy_bytes();
    printf("256 reloads, 8192 registrations: heap %zu -> %zu\n", before, after);
    CHECK(after <= before + 65536);
    return 0;
}
