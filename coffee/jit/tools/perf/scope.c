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
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif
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
#elif defined(__APPLE__)
    /* CLOCK_MONOTONIC can quantize a complete zero-argument batch to 0. */
    return (int64_t)mach_absolute_time();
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

static void measure(cfjit_ctx ctx, int64_t module, const char *name, int n, int raw) {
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
        for (int k = 0; k < (raw ? 2 : 4); k++) {
            int variant = (k + sample + 4) % 4;
            if (raw) variant = 2 + variant % 2;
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
            if (raw && sample >= 0)
                printf("%d,%s-%d,%d,%.3f,-1\n", sample, methods[variant], n, CALLS, elapsed * scale);
            if (sample >= 0) ns[variant][sample] = scale * elapsed / CALLS;
        }
    }
    if (raw) return;
    for (int i = 0; i < 4; i++) {
        double *v = ns[i];
        qsort(v, SAMPLES, sizeof *v, compare);
        printf("%s,%d,%d,%d,%.3f,%.3f,%.3f\n", methods[i], n, SAMPLES, CALLS,
               (v[49] + v[50]) / 2, v[94], v[98]);
    }
}

/* Use the same two-argument arithmetic for the indirect C call and the
 * checked Coffee paths. Charge one scope acquisition per group of rows.
 * A volatile function pointer prevents inlining the native control. */
typedef int64_t (*product_fn)(int64_t, int64_t);
static int64_t product(int64_t a, int64_t b) { return a * b; }
static product_fn volatile native_product = product;
static int64_t scaled_product(int64_t a, int64_t b) { return (a * b) * 7 + 5; }
static int64_t shifted_product(int64_t a, int64_t b) { return (a + 1) * (b - 2); }

struct fixture {
    cfjit_ctx ctx;
    const char *name;
    product_fn volatile reference;
};

static void product_scalar(cfjit_scope token, void *user) {
    int rows = *(const int *)user;
    for (int i = 0; i < rows; ++i)
        CHECK(!cfjit_scope_i64v(token, inputs + 2*i, 2, outputs + i));
}

static void product_bulk(cfjit_scope token, void *user) {
    CHECK(!cfjit_scope_batch_i64(token, inputs, 2, *(const int *)user, outputs));
}

static void group_cost(cfjit_ctx ctx, int64_t module, const char *path) {
    FILE *csv = fopen(path, "w");
    CHECK(csv);
    fprintf(csv, "rows,path,samples,calls_per_sample,ns_p50,ns_p95,ns_p99\n");
    const char *methods[] = {"native", "bound", "scope", "batch"};
    cfjit_bound_i64 key;
    CHECK(!cfjit_bind_i64(ctx, "product", 2, &key, NULL, 0));
    for (int rows = 1; rows <= CALLS; rows *= 8) {
        double ns[4][SAMPLES];
        for (int sample = -4; sample < SAMPLES; ++sample) {
            for (int i = 0; i < rows; ++i) {
                inputs[2*i] = (sample + 1) * 53 - i;
                inputs[2*i + 1] = i * 3 + 11;
                expected[i] = inputs[2*i] * inputs[2*i + 1];
            }
            for (int k = 0; k < 4; ++k) {
                int variant = (sample + k + 4) % 4;
                memset(outputs, 0x80, sizeof outputs);
                product_fn ref = native_product;
                int64_t start = now();
                for (int j = 0; j < CALLS; j += rows) {
                    if (!variant) {
                        for (int i = 0; i < rows; ++i)
                            outputs[i] = ref(inputs[2*i], inputs[2*i+1]);
                    } else if (variant == 1) {
                        for (int i = 0; i < rows; ++i)
                            CHECK(!cfjit_call_bound_i64v(ctx, &key, inputs + 2*i, 2,
                                                        outputs + i, NULL, 0));
                    } else {
                        CHECK(!cfjit_with_scope(ctx, module, "product", cfjit_scope_i64(2),
                            variant == 2 ? product_scalar : product_bulk, &rows, NULL, 0));
                    }
                }
                int64_t elapsed = now() - start;
                CHECK(!memcmp(expected, outputs, sizeof(int64_t) * rows));
                if (sample >= 0) ns[variant][sample] = scale * elapsed / CALLS;
            }
        }
        for (int k = 0; k < 4; ++k) {
            double *v = ns[k];
            qsort(v, SAMPLES, sizeof *v, compare);
            CHECK(v[0] > 0);
            CHECK(fprintf(csv, "%d,%s,%d,%d,%.3f,%.3f,%.3f\n", rows, methods[k],
                          SAMPLES, CALLS, (v[49]+v[50])/2, v[94], v[98]) > 0);
        }
    }
    CHECK(!fclose(csv));
}

/* Separate from the historical group matrix. Compare identical inputs in
 * fresh processes, with just one live reservation across the hot calls. */
static int64_t cpu_time(void) {
#ifdef _WIN32
    return -1; /* GetThreadTimes is too coarse for these short batches. */
#else
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t));
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
#endif
}

static void paired_cost(cfjit_scope token, void *user) {
    const cfjit_i64_binary fn = cfjit_i64_binary_from_scope(token);
    const char *methods[] = {"native", "vector", "callable", "bound", "direct"};
    const struct fixture *f = user;
    const cfjit_ctx ctx = f->ctx;
    cfjit_bound_i64 key;
    CHECK(!cfjit_bind_i64(ctx, f->name, 2, &key, NULL, 0));
    puts("sample,path,calls,wall_ns,cpu_ns");
    for (int sample = -4; sample < SAMPLES; ++sample) {
        for (int i = 0; i < CALLS; i++) {
            inputs[2*i] = (sample + 1) * 53 - i;
            inputs[2*i+1] = i * 3 + 11;
            expected[i] = f->reference(inputs[2*i], inputs[2*i+1]);
        }
        for (int k = 0; k < 5; ++k) {
            int variant = (sample + k + 5) % 5;
            memset(outputs, 0x80, sizeof outputs);
            product_fn ref = f->reference;
            int64_t cpu = cpu_time();
            int64_t start = now();
            if (variant == 0) {
                for (int i = 0; i < CALLS; ++i)
                    outputs[i] = ref(inputs[2*i], inputs[2*i+1]);
            } else if (variant == 1) {
                for (int i = 0; i < CALLS; ++i)
                    CHECK(!cfjit_scope_i64v(token, inputs + 2*i, 2, outputs + i));
            } else if (variant == 2) {
                for (int i = 0; i < CALLS; ++i)
                    CHECK(!cfjit_i64_binary_call(fn, inputs[2*i], inputs[2*i+1], outputs + i));
            } else if (variant == 4) {
                /* Both v0.13.1 and newer builds export the direct signature. */
                for (int i = 0; i < CALLS; ++i) {
#if defined(CFJIT_PERF_DIRECT) && CFJIT_PERF_DIRECT
                    CHECK(!cfjit_direct_i64_2(token, inputs[2*i], inputs[2*i+1], outputs + i));
#else
                    CHECK(!cfjit_scope_i64_2(token, inputs[2*i], inputs[2*i+1], outputs + i));
#endif
                }
            } else {
                for (int i = 0; i < CALLS; ++i)
                    CHECK(!cfjit_call_bound_i64v(ctx, &key, inputs + 2*i, 2, outputs + i, NULL, 0));
            }
            int64_t elapsed = now() - start;
            if (cpu >= 0) cpu = cpu_time() - cpu;
            CHECK(!memcmp(expected, outputs, sizeof expected));
            if (sample >= 0)
                printf("%d,%s,%d,%.3f,%lld\n", sample, methods[variant], CALLS,
                       elapsed * scale, (long long)cpu);
        }
    }
}

static double fp_args[4 * CALLS], fp_out[CALLS], fp_expected[CALLS];
struct fp_mode { int arity, batch; };

static void fp_scope(cfjit_scope token, void *data) {
    const struct fp_mode *mode = data;
    int n = mode->arity;
    if (mode->batch) {
        CHECK(!cfjit_scope_batch_f64(token, n ? fp_args : NULL, n, CALLS, fp_out));
    } else {
        for (int i = 0; i < CALLS; ++i)
            CHECK(!cfjit_scope_f64v(token, n ? fp_args + n*i : NULL, n, fp_out+i));
    }
}

/* Exact binary fractions make register order and row stride observable. */
static void measure_fp(cfjit_ctx ctx, int64_t module) {
    const char *methods[] = {"checked", "scope", "batch"};
    const double weights[] = {1, -2, 3, -4};
    puts("sample,path,calls,wall_ns,cpu_ns");
    for (int n = 0; n <= 4; ++n) {
        char name[] = "fp0";
        name[2] = (char)('0' + n);
        for (int s = -4; s < SAMPLES; ++s) {
            for (int i = 0; i < CALLS; ++i) {
                fp_expected[i] = 0.25;
                for (int j = 0; j < n; ++j) {
                    double x = (i * (j + 1) - 500 + s - 3*j) * 0.125;
                    fp_args[n*i+j] = x;
                    fp_expected[i] += weights[j] * x;
                }
            }
            for (int k = 0; k < 3; ++k) {
                int method = (k + s + 6) % 3;
                struct fp_mode mode = {n, method == 2};
                memset(fp_out, 0xff, sizeof fp_out);
                int64_t cpu = cpu_time();
                int64_t start = now();
                if (method == 0) {
                    for (int i = 0; i < CALLS; ++i)
                        CHECK(!cfjit_call_f64v(ctx, name, n ? fp_args + n*i : NULL,
                                               n, fp_out+i, NULL, 0));
                } else {
                    CHECK(!cfjit_with_scope(ctx, module, name, cfjit_scope_f64(n),
                                            fp_scope, &mode, NULL, 0));
                }
                int64_t elapsed = now() - start;
                if (cpu >= 0) cpu = cpu_time() - cpu;
                CHECK(!memcmp(fp_expected, fp_out, sizeof fp_out));
                if (s >= 0)
                    printf("%d,%s-%d,%d,%.3f,%lld\n", s, methods[method], n,
                           CALLS, elapsed * scale, (long long)cpu);
            }
        }
    }
}

int main(int argc, char **argv) {
    CHECK(argc == 2 || argc == 3);
#ifdef _WIN32
    LARGE_INTEGER frequency;
    CHECK(QueryPerformanceFrequency(&frequency));
    scale = 1e9 / frequency.QuadPart;
#elif defined(__APPLE__)
    mach_timebase_info_data_t timebase;
    CHECK(mach_timebase_info(&timebase) == KERN_SUCCESS && timebase.denom);
    scale = (double)timebase.numer / timebase.denom;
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
    if (argc == 3 && !strcmp(argv[2], "--float")) {
        measure_fp(ctx, module);
        CHECK(!cfjit_close(ctx));
        return fflush(stdout) || ferror(stdout);
    }
    if (argc == 3 && !strncmp(argv[2], "--paired", 8)) {
        struct fixture fixtures[] = {
            {ctx, "product", product},
            {ctx, "scaled_product", scaled_product},
            {ctx, "shifted_product", shifted_product}
        };
        int which = !strcmp(argv[2], "--paired-scaled") ? 1 :
                    !strcmp(argv[2], "--paired-shifted") ? 2 : 0;
        CHECK(!cfjit_with_scope(ctx, module, fixtures[which].name, cfjit_scope_i64(2),
                                paired_cost, &fixtures[which], NULL, 0));
        CHECK(!cfjit_close(ctx));
        return fflush(stdout) || ferror(stdout);
    }
    if (argc == 3 && !strcmp(argv[2], "--wide")) {
        const char *names[] = {"sum_three", "sum_four", "sum_five", "sum_six", "sum_seven", "sum_eight"};
        puts("sample,path,calls,wall_ns,cpu_ns");
        for (int n = 3; n <= 8; ++n) measure(ctx, module, names[n-3], n, 1);
        CHECK(!cfjit_close(ctx));
        return fflush(stdout) || ferror(stdout);
    }
    puts("path,arity,samples,calls_per_sample,ns_p50,ns_p95,ns_p99");
    measure(ctx, module, "sum_zero", 0, 0);
    measure(ctx, module, "sum_one", 1, 0);
    measure(ctx, module, "sum_four", 4, 0);
    measure(ctx, module, "sum_eight", 8, 0);
    CHECK(!cfjit_with_scope(ctx, module, "wide_affine", cfjit_scope_i64(1),
                            check_wide, NULL, NULL, 0));
    if (argc == 3) group_cost(ctx, module, argv[2]);
    CHECK(!cfjit_close(ctx));
    return fflush(stdout) || ferror(stdout);
}
