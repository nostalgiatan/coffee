/* Linux/glibc 2.33+. Build with -ldl only, so dlclose actually unloads
 * the supplied library. Optionally pass tools/perf's wide.cflib to
 * exercise both the first and the reused workspace before dlclose. */
#define _GNU_SOURCE
#include "cfjit.h"
#include <dlfcn.h>
#if defined(__GLIBC_PREREQ)
#if __GLIBC_PREREQ(2, 33)
#define HAVE_RELOAD_METRICS 1
#include <malloc.h>
#endif
#endif
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

#ifndef HAVE_RELOAD_METRICS
int main(void) {
    puts("SKIP reload heap accounting requires glibc 2.33+");
    return 0;
}
#else
static void *image;
static long size;

static void cycle(const char *path) {
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    CHECK(lib);
    cfjit_ctx (*create)(void) = dlsym(lib, "cfjit_owner_new");
    int64_t (*close_ctx)(cfjit_ctx) = dlsym(lib, "cfjit_close");
    CHECK(create && close_ctx);
    CHECK(!dlsym(lib, "cfjit_release_globals"));
    CHECK(!dlsym(lib, "cfjit_materialize"));
    CHECK(!dlsym(lib, "cfjit_dispatch_f64"));
    CHECK(!dlsym(lib, "cfjit_scope_run"));
    CHECK(!dlsym(lib, "cfjit_scope_slot"));
    CHECK(!dlsym(lib, "cfjit_scope_apply"));
    CHECK(!dlsym(lib, "cfjit_scope_apply_checked"));
    CHECK(!dlsym(lib, "cfjit_scope_wide_rows"));
    CHECK(!dlsym(lib, "cfjit_scope_f64_rows0"));
    CHECK(!dlsym(lib, "cfjit_scope_f64_rows1"));
    CHECK(!dlsym(lib, "cfjit_scope_f64_rows2"));
    CHECK(!dlsym(lib, "cfjit_scope_f64_rows3"));
    CHECK(!dlsym(lib, "cfjit_scope_f64_rows4"));
    CHECK(!dlsym(lib, "cfjit_scope_invalidate"));

    /* Closing the last context must leave this library usable and must
     * never make a stale handle valid again. Exercise multiple slots. */
    cfjit_ctx first = create();
    CHECK(first > 0 && close_ctx(first) == 0);
    cfjit_ctx a = create(), b = create();
    CHECK(a > 0 && b > 0 && a != b && close_ctx(first) == -1);
    if (image) {
        int64_t (*load)(cfjit_ctx, const void *, int64_t, char *, int64_t) =
            dlsym(lib, "cfjit_load");
        int64_t (*call)(cfjit_ctx, const char *, const int64_t *, int64_t,
                        int64_t *, char *, int64_t) = dlsym(lib, "cfjit_call_i64v");
        int64_t arg = -13, out;
        CHECK(load && call && load(a, image, size, NULL, 0) > 0);
        CHECK(!call(a, "export_with_a_common_prefix_for_lookup_127",
                    &arg, 1, &out, NULL, 0) && out == 114);
        CHECK(!call(a, "export_with_a_common_prefix_for_lookup_2",
                    &arg, 1, &out, NULL, 0) && out == -11);
        /* Reuse the second call's workspace between the two extrema. */
        CHECK(!call(a, "export_with_a_common_prefix_for_lookup_64",
                    &arg, 1, &out, NULL, 0) && out == 51);
        CHECK(!call(a, "export_with_a_common_prefix_for_lookup_127",
                    &arg, 1, &out, NULL, 0) && out == 114);
    }
    CHECK(close_ctx(b) == 0 && close_ctx(a) == 0);
    CHECK(dlclose(lib) == 0);
}

int main(int argc, char **argv) {
    CHECK(argc == 2 || argc == 3);
    if (argc == 3) {
        FILE *f = fopen(argv[2], "rb");
        CHECK(f && !fseek(f, 0, SEEK_END));
        size = ftell(f);
        CHECK(size > 0 && !fseek(f, 0, SEEK_SET));
        image = malloc((size_t)size);
        CHECK(image && fread(image, 1, (size_t)size, f) == (size_t)size && !fclose(f));
    }
    void *unused = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK(unused && dlclose(unused) == 0);

    /* Warm the loader and allocator caches first. Measure live heap,
     * independent of resident pages retained by the allocator. */
    for (int i = 0; i < 128; ++i) cycle(argv[1]);
    CHECK(!dlopen(argv[1], RTLD_NOW | RTLD_NOLOAD));
    size_t before = mallinfo2().uordblks;
    for (int i = 0; i < 512; ++i) cycle(argv[1]);
    size_t after = mallinfo2().uordblks;
    printf("512 cfjit reloads: heap before=%zu after=%zu\n", before, after);
    /* Allow a little cache variation, less than one minimum glibc
     * allocation left behind per cycle on a 64-bit host. */
    CHECK(after <= before + 8192);
    free(image);
    return 0;
}
#endif
