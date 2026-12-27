/* Pass the native contention.cflib. Each sample includes 4096 successful
 * calls, with one scope acquisition and release for the scoped variants.
 * Prebinding, argument setup and result validation are outside the timer. */
#define _POSIX_C_SOURCE 200809L
#include "../../include/cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "scope.c:%d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

enum { CALLS = 4096, SAMPLES = 100 };
static int64_t inputs[8 * CALLS], outputs[CALLS], expected[CALLS];
static double scale = 1;
static int64_t now(void) {
#ifdef _WIN32
    LARGE_INTEGER value;
    CHECK(QueryPerformanceCounter(&value));
    return value.QuadPart;
#else
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
#endif
}

static void scalar(cfjit_scope token, void *data) {
    int n = *(const int *)data;
    for (int i = 0; i < CALLS; i++)
        CHECK(!cfjit_scope_i64v(token, inputs + n * i, n, outputs + i));
}

static void batch(cfjit_scope token, void *data) {
    int n = *(const int *)data;
    CHECK(!cfjit_scope_batch_i64(token, inputs, n, CALLS, outputs));
}

static void check_wide(cfjit_scope token, void *user) {
    (void)user;
    int64_t src[] = {INT64_MIN, INT64_MAX, 0, 1, -1, -8589934599LL, 8589934599LL};
    int64_t dst[8];
    for (int n = 1; n <= 7; n++) {
        dst[n] = 73;
        CHECK(!cfjit_scope_batch_i64(token, src, 1, n, dst));
        CHECK(dst[n] == 73);
        for (int i = 0; i < n; i++) {
            int64_t scalar;
            CHECK(!cfjit_scope_i64v(token, src + i, 1, &scalar));
            CHECK(dst[i] == scalar);
            CHECK((uint64_t)scalar == 17 - (uint64_t)src[i] * UINT64_C(8589934599));
        }
    }
}

static int compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void measure(cfjit_ctx ctx, int64_t module, const char *name, int n) {
    cfjit_bound_i64 key;
    CHECK(!cfjit_bind_i64(ctx, name, n, &key, NULL, 0));
    const char *methods[] = {"named", "bound", "scope", "batch"};
    double ns[4][SAMPLES];
    for (int sample = -4; sample < SAMPLES; sample++) {
        for (int i = 0; i < CALLS; i++) {
            expected[i] = 101;
            for (int j = 0; j < n; j++) {
                inputs[n * i + j] = (sample + i) * 7 - j * 5;
                expected[i] += inputs[n * i + j] * (j + 1);
            }
        }
        for (int k = 0; k < 4; k++) {
            int variant = (k + sample + 4) % 4;
            memset(outputs, 0x80, sizeof outputs);
            int64_t start = now();
            if (variant == 0) {
                for (int i = 0; i < CALLS; i++)
                    CHECK(!cfjit_call_i64v(ctx, name, inputs + n * i, n, outputs + i, NULL, 0));
            } else if (variant == 1) {
                for (int i = 0; i < CALLS; i++)
                    CHECK(!cfjit_call_bound_i64v(ctx, &key, inputs + n * i, n, outputs + i, NULL, 0));
            } else {
                CHECK(!cfjit_with_scope(ctx, module, name, cfjit_scope_i64(n),
                                        variant == 2 ? scalar : batch, &n, NULL, 0));
            }
            int64_t elapsed = now() - start;
            CHECK(!memcmp(expected, outputs, sizeof expected));
            if (sample >= 0) ns[variant][sample] = scale * elapsed / CALLS;
        }
    }
    for (int i = 0; i < 4; i++) {
        double *v = ns[i];
        qsort(v, SAMPLES, sizeof *v, compare);
        printf("%s,%d,%d,%d,%.3f,%.3f,%.3f\n", methods[i], n, SAMPLES, CALLS,
               (v[49] + v[50]) / 2, v[94], v[98]);
    }
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
#ifdef _WIN32
    LARGE_INTEGER frequency;
    CHECK(QueryPerformanceFrequency(&frequency));
    scale = 1e9 / frequency.QuadPart;
#endif
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc((size_t)n);
    CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n && !fclose(f));
    cfjit_ctx ctx = cfjit_owner_new();
    CHECK(ctx > 0);
    int64_t module = cfjit_load(ctx, data, n, NULL, 0);
    free(data);
    CHECK(module > 0);
    puts("path,arity,samples,calls_per_sample,ns_p50,ns_p95,ns_p99");
    measure(ctx, module, "sum_zero", 0);
    measure(ctx, module, "sum_one", 1);
    measure(ctx, module, "sum_four", 4);
    measure(ctx, module, "sum_eight", 8);
    CHECK(!cfjit_with_scope(ctx, module, "wide_affine", cfjit_scope_i64(1),
                            check_wide, NULL, NULL, 0));
    CHECK(!cfjit_close(ctx));
    return fflush(stdout) || ferror(stdout);
}
