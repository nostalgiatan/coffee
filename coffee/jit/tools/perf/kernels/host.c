/* Run ./kernels DIR against trusted modules only. Startup and correctness
 * checks are outside the timers. mix reports ns/call over 4096 scalar calls.
 * filter and branch report ns/65536 rows (rows/s = 65536e9 / ns).
 * Clang and AOT call through the C ABI. JIT includes checked dispatch. */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { ROWS = 65536, CALLS = 4096, SAMPLES = 16 };
enum { CLANG, AOT, JIT, ENGINES };
static const char *const labels[] = {"clang", "aot", "jit"};
static int64_t keys[ROWS], values[ROWS], expected[CALLS], results[CALLS];
static cfjit_ctx ctx;

extern int64_t clang_mix(int64_t), coffee_mix(int64_t);
extern int64_t clang_filter(int64_t, int64_t, int64_t);
extern int64_t coffee_filter(int64_t, int64_t, int64_t);
extern int64_t clang_branch(int64_t, int64_t, int64_t);
extern int64_t coffee_branch(int64_t, int64_t, int64_t);

static void fail(const char *message) {
    fprintf(stderr, "kernel benchmark: %s\n", message);
    exit(1);
}

static int64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock_gettime");
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static void *read_module(const char *dir, const char *module, int64_t *length) {
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s", dir, module);
    if (n < 0 || (size_t)n >= sizeof path) fail("module path");
    FILE *f = fopen(path, "rb");
    if (!f || fseek(f, 0, SEEK_END)) fail("open module");
    long bytes = ftell(f);
    if (bytes <= 0 || fseek(f, 0, SEEK_SET)) fail("module length");
    void *data = malloc((size_t)bytes);
    if (!data || fread(data, 1, (size_t)bytes, f) != (size_t)bytes || fclose(f))
        fail("read module");
    *length = bytes;
    return data;
}

static void load(const char *dir, const char *module) {
    char err[512] = {0};
    int64_t bytes;
    void *data = read_module(dir, module, &bytes);
    ctx = cfjit_owner_new();
    if (ctx <= 0) fail("new context");
    if (cfjit_load(ctx, data, bytes, err, sizeof err) <= 0) fail(err);
    free(data);
}

static int64_t checked(const char *name, const int64_t *args, int64_t n) {
    int64_t out;
    char err[512];
    if (cfjit_call_i64v(ctx, name, args, n, &out, err, sizeof err)) fail(err);
    return out;
}

/* Compare both CFL2 representations of the exact same exported function.
 * Input I/O, creating the owner and printing are outside all intervals. */
static void profiles(const char *dir) {
    const char *names[] = {"portable", "runtime"};
    int64_t bytes[2];
    void *data[] = {read_module(dir, "profile-portable.cflib", &bytes[0]),
                    read_module(dir, "profile-runtime.cflib", &bytes[1])};
    for (int s = 0; s < SAMPLES + 2; ++s) {
        const int64_t args[] = {17 + s, 37};
        for (int j = 0; j < 2; ++j) {
            int k = (s + j) % 2;
            char err[512] = {0};
            ctx = cfjit_owner_new();
            if (ctx <= 0) fail("profile owner");
            int64_t start = now();
            if (cfjit_load(ctx, data[k], bytes[k], err, sizeof err) <= 0) fail(err);
            int64_t ready = now();
            int64_t value = checked("line_total", args, 2);
            int64_t called = now();
            if (cfjit_close(ctx)) fail("profile close");
            int64_t end = now();
            if (value != args[0] * args[1] + 17) fail("profile result");
            if (s >= 2) {
                printf("profile_%s_load %.0f\n", names[k], (double)(ready - start));
                printf("profile_%s_first %.0f\n", names[k], (double)(called - ready));
                printf("profile_%s_close %.0f\n", names[k], (double)(end - called));
            }
        }
    }
    free(data[0]);
    free(data[1]);
}

static uint32_t next(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 16;
}

static int64_t sample_mix(int engine) {
    int64_t begin = now();
    if (engine == JIT) {
        for (int i = 0; i < CALLS; ++i) results[i] = checked("coffee_mix", keys + i, 1);
    } else if (engine == AOT) {
        for (int i = 0; i < CALLS; ++i) results[i] = coffee_mix(keys[i]);
    } else {
        for (int i = 0; i < CALLS; ++i) results[i] = clang_mix(keys[i]);
    }
    int64_t mix_ns = now() - begin;
    if (memcmp(expected, results, sizeof results)) fail("mix result");
    return mix_ns;
}

static void sample(int engine, const int64_t *args, int64_t sum, int64_t score, int emit, int sorted) {
    int64_t mix_ns = sorted ? 0 : sample_mix(engine);
    int64_t begin = now();
    int64_t a = engine == JIT ? checked("coffee_filter", args, 3)
              : engine == AOT ? coffee_filter(args[0], args[1], args[2])
                              : clang_filter(args[0], args[1], args[2]);
    int64_t filter_ns = now() - begin;
    if (a != sum) fail("filter result");

    begin = now();
    int64_t b = engine == JIT ? checked("coffee_branch", args, 3)
              : engine == AOT ? coffee_branch(args[0], args[1], args[2])
                              : clang_branch(args[0], args[1], args[2]);
    int64_t branch_ns = now() - begin;
    if (b != score) fail("branch result");
    if (emit) {
        const char *suffix = sorted ? "_sorted" : "";
        if (!sorted) printf("%s_mix %.6f\n", labels[engine], (double)mix_ns / CALLS);
        printf("%s_filter%s %.0f\n", labels[engine], suffix, (double)filter_ns);
        printf("%s_branch%s %.0f\n", labels[engine], suffix, (double)branch_ns);
    }
}

/* Re-run just the scoring function in a fresh owner without neighboring
 * functions. Keep the input stream identical to the multi-export module. */
static void standalone(const char *dir, const int64_t *args) {
    load(dir, "scoring.cflib");
    uint32_t state = 42;
    for (int sorted = 0; sorted <= 1; ++sorted) {
        for (int s = 0; s < SAMPLES + 2; ++s) {
            for (int i = 0; i < ROWS; ++i) {
                keys[i] = sorted ? (uint32_t)i : next(&state);
                values[i] = next(&state);
            }
            int64_t score = clang_branch(args[0], args[1], args[2]);
            int64_t start = now();
            int64_t result = checked("coffee_branch", args, 3);
            int64_t ns = now() - start;
            if (result != score) fail("single export result");
            if (s >= 2) printf("jit_single_branch%s %.0f\n", sorted ? "_sorted" : "", (double)ns);
        }
    }
    if (cfjit_close(ctx)) fail("close single export");
}

int main(int argc, char **argv) {
    if (argc != 2 && (argc != 3 || strcmp(argv[2], "--standalone"))) fail("expected DIR [--standalone]");
    load(argv[1], "work.cflib");
    int64_t edges[] = {INT64_MIN, -1, 8191, 8192, 32767, 32768, INT64_MAX};
    int64_t weights[] = {1, 2, 4, 8, 16, 32, 64};
    const int64_t bounds[] = {(intptr_t)edges, (intptr_t)weights, 7};
    if (clang_filter(bounds[0], bounds[1], 7) != 24 ||
        coffee_filter(bounds[0], bounds[1], 7) != 24 ||
        checked("coffee_filter", bounds, 3) != 24) fail("filter boundaries");
    const int64_t args[] = {(intptr_t)keys, (intptr_t)values, ROWS};
    uint32_t state = 42;
    for (int s = 0; s < SAMPLES + 2; ++s) {
        /* Same reproducible input stream for every build. Rotate which
         * engine goes first. No timed code constructs the inputs. */
        for (int i = 0; i < ROWS; ++i) {
            keys[i] = next(&state);
            values[i] = next(&state);
        }
        for (int i = 0; i < CALLS; ++i) expected[i] = clang_mix(keys[i]);
        int64_t sum = clang_filter(args[0], args[1], args[2]);
        int64_t score = clang_branch(args[0], args[1], args[2]);
        for (int i = 0; i < ENGINES; ++i)
            sample((s + i) % ENGINES, args, sum, score, s >= 2, 0);
    }
    /* One of each 16-bit key in order, with a fresh value column. */
    for (int i = 0; i < ROWS; ++i) keys[i] = i;
    for (int s = 0; s < SAMPLES + 2; ++s) {
        for (int i = 0; i < ROWS; ++i) values[i] = next(&state);
        int64_t sum = clang_filter(args[0], args[1], args[2]);
        int64_t score = clang_branch(args[0], args[1], args[2]);
        for (int i = 0; i < ENGINES; ++i)
            sample((s + i) % ENGINES, args, sum, score, s >= 2, 1);
    }
    if (cfjit_close(ctx)) fail("close context");
    if (argc == 3) standalone(argv[1], args);
    profiles(argv[1]);
    return fflush(stdout) || ferror(stdout);
}
