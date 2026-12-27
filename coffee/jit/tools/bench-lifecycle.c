/* Linux, trusted code only. Each sample opens a library and closes its
 * managed context with the module still loaded. Read the module once,
 * outside the timed region. Library A is the positional argument, B is -b.
 * cc -std=c11 -O2 bench-lifecycle.c -ldl -pthread -o bench-lifecycle */
#define _POSIX_C_SOURCE 200809L
#include "../include/cfjit.h"
#include <dlfcn.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#ifdef TRACE_HEAP
#include <malloc.h>
#endif

struct workload {
    const char *entry;
    void *bytes;
    int64_t size, expected, argc, args[8], calls;
};

static void fail(const char *why) {
    fprintf(stderr, "bench-lifecycle: %s\n", why && *why ? why : "library operation failed");
    exit(1);
}

static int64_t number(const char *s) {
    char *end;
    errno = 0;
    intmax_t n = strtoimax(s, &end, 10);
    if (errno || end == s || *end || n < INT64_MIN || n > INT64_MAX)
        fail("expected a signed 64-bit decimal integer");
    return n;
}

static int64_t now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) fail("clock_gettime failed");
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static void *resolve(void *lib, const char *symbol) {
    void *ptr = dlsym(lib, symbol);
    if (!ptr) fail(dlerror());
    return ptr;
}

static void sample(const struct workload *w, const char *path, char label, int round) {
    char err[512] = {0};
    int64_t out = 0;
    int64_t start = now();
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) fail(dlerror());
    int64_t opened = now();
    __typeof__(&cfjit_owner_new) create = resolve(lib, "cfjit_owner_new");
    __typeof__(&cfjit_load) load = resolve(lib, "cfjit_load");
    __typeof__(&cfjit_call_i64v) call = resolve(lib, "cfjit_call_i64v");
    __typeof__(&cfjit_close) close_ctx = resolve(lib, "cfjit_close");
    int64_t resolved = now();
    cfjit_ctx ctx = create();
    if (ctx <= 0) fail("cfjit_owner_new failed");
    int64_t created = now();
    if (load(ctx, w->bytes, w->size, err, sizeof err) <= 0) fail(err);
    int64_t loaded = now();
    if (call(ctx, w->entry, w->args, w->argc, &out, err, sizeof err)) fail(err);
    if (out != w->expected) fail("unexpected first result");
    int64_t first = now();
    for (int64_t i = 0; i < w->calls; ++i) {
        if (call(ctx, w->entry, w->args, w->argc, &out, err, sizeof err)) fail(err);
        if (out != w->expected) fail("unexpected repeated result");
    }
#ifdef TRACE_HEAP
    struct mallinfo2 before = mallinfo2();
#endif
    int64_t hot = now();
    if (close_ctx(ctx)) fail("cfjit_close failed");
    int64_t closed = now();
#ifdef TRACE_HEAP
    struct mallinfo2 after = mallinfo2();
    if (round >= 0)
        fprintf(stderr, "%d,%zu,%zu,%zu,%zu,%zu,%zu\n", round + 1,
                before.arena, after.arena, before.uordblks, after.uordblks,
                before.hblkhd, after.hblkhd);
#endif
    if (dlclose(lib)) fail(dlerror());
    int64_t end = now();
    if (round >= 0)
        printf("%c,%d,%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64
               ",%" PRId64 ",%.3f,%" PRId64 ",%" PRId64 "\n",
               label, round + 1, opened - start, resolved - opened, created - resolved,
               loaded - created, first - loaded, w->calls, (double)(hot - first) / w->calls,
               closed - hot, end - closed);
}

int main(int argc, char **argv) {
    struct workload w = {.calls = 10000};
    int64_t rounds = 30;
    const char *libs[2] = {NULL, NULL};
    int opt;
    /* Stop parsing at the first library so negative inputs remain positional. */
    while ((opt = getopt(argc, argv, "+b:r:n:")) != -1) {
        if (opt == 'b') libs[1] = optarg;
        else if (opt == 'r') rounds = number(optarg);
        else if (opt == 'n') w.calls = number(optarg);
        else return 2;
    }
    w.argc = argc - optind - 4;
    if (w.argc < 0 || w.argc > 8 || rounds <= 0 || rounds > INT_MAX || w.calls <= 0) {
        fprintf(stderr, "usage: %s [-r rounds] [-n hot_calls] [-b other.so] "
                "libcfjit.so trusted.cflib entry expected [arg ...]\n", argv[0]);
        return 2;
    }
    libs[0] = argv[optind];
    w.entry = argv[optind + 2];
    w.expected = number(argv[optind + 3]);
    for (int i = 0; i < w.argc; ++i) w.args[i] = number(argv[optind + 4 + i]);
    FILE *f = fopen(argv[optind + 1], "rb");
    if (!f || fseek(f, 0, SEEK_END) || (w.size = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET))
        fail("cannot open or size module");
    w.bytes = malloc(w.size);
    if (!w.bytes || fread(w.bytes, 1, w.size, f) != (size_t)w.size || fclose(f))
        fail("cannot read module");

#ifdef TRACE_HEAP
    fputs("round,arena_pre,arena_post,used_pre,used_post,mapped_pre,mapped_post\n", stderr);
#endif
    puts("library,round,dlopen_ns,dlsym_ns,owner_new_ns,load_ns,first_ns,"
         "hot_calls,hot_ns_per_call,close_ns,dlclose_ns");
    int count = libs[1] ? 2 : 1;
    for (int r = -2; r < rounds; ++r) {
        for (int i = 0; i < count; ++i) {
            int k = (i + (r % 2 != 0)) % count;
            sample(&w, libs[k], 'A' + k, r);
        }
    }
    free(w.bytes);
    return fflush(stdout) || ferror(stdout);
}
