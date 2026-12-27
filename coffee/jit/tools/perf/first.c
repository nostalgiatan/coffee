/* Fresh process, same C caller for both AOT libraries and the checked JIT.
 * Emit absolute CLOCK_MONOTONIC timestamps so the parent can include exec. */
#define _POSIX_C_SOURCE 200809L
#include "../../include/cfjit.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define REQUIRE(c) do { if (!(c)) { fprintf(stderr, "first.c:%d: %s\n", __LINE__, #c); exit(1); } } while (0)

static int64_t now(void) {
    struct timespec t;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

int main(int argc, char **argv) {
    int64_t entered = now();
    REQUIRE(argc == 3 || argc == 4);
    int64_t args[2] = {atoll(argv[2]), 37};
    REQUIRE(args[0] >= 0 && args[0] < 1000000);
    int64_t result = 0, resolved, ready, returned;
    int64_t start = now();
    void *handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    REQUIRE(handle);
    int64_t opened = now();
    if (argc == 3) {
        int64_t (*fn)(int64_t, int64_t) = dlsym(handle, "line_total");
        REQUIRE(fn);
        resolved = ready = now();
        result = fn(args[0], args[1]);
        returned = now();
    } else {
        __typeof__(&cfjit_owner_new) create = dlsym(handle, "cfjit_owner_new");
        __typeof__(&cfjit_load) load = dlsym(handle, "cfjit_load");
        __typeof__(&cfjit_call_i64v) call = dlsym(handle, "cfjit_call_i64v");
        __typeof__(&cfjit_close) close_ctx = dlsym(handle, "cfjit_close");
        REQUIRE(create && load && call && close_ctx);
        resolved = now();
        FILE *file = fopen(argv[3], "rb");
        REQUIRE(file && !fseek(file, 0, SEEK_END));
        long size = ftell(file);
        REQUIRE(size > 0 && !fseek(file, 0, SEEK_SET));
        void *bytes = malloc(size);
        REQUIRE(bytes && fread(bytes, 1, size, file) == (size_t)size && !fclose(file));
        char err[512];
        cfjit_ctx ctx = create();
        REQUIRE(ctx > 0 && load(ctx, bytes, size, err, sizeof err) > 0);
        free(bytes);
        ready = now();
        int64_t rc = call(ctx, "line_total", args, 2, &result, err, sizeof err);
        returned = now();
        REQUIRE(rc == 0 && close_ctx(ctx) == 0);
    }
    REQUIRE(result == args[0] * args[1] + 17 && !dlclose(handle));
    printf("%" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 "\n",
           entered, start, opened, resolved, ready, returned);
    return 0;
}
