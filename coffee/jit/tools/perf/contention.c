/* Linux: cc -std=c11 -O2 -Wall -Wextra -Werror -pthread contention.c -ldl -o contention
 * ./contention libcfjit.so contention.cflib > contention.csv
 * Measure complete concurrent rounds, divided by successful reader calls.
 * Wall and process CPU include synchronization, retries and one concurrent
 * owner replacement per update round. They exclude thread creation, initial
 * binding, input preparation and post-round validation. */
#define _POSIX_C_SOURCE 200809L
#include "../../include/cfjit.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "contention.c:%d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

enum { READERS = 4, CALLS = 1024, SAMPLES = 100, WARMUP = 3 };

static __typeof__(&cfjit_owner_new) create;
static __typeof__(&cfjit_owner_replace) replace;
static __typeof__(&cfjit_owner_drain) drain;
static __typeof__(&cfjit_close) close_ctx;
static __typeof__(&cfjit_load) load;
static __typeof__(&cfjit_call_i64v) named;
static __typeof__(&cfjit_bind_i64) bind_entry;
static __typeof__(&cfjit_call_bound_i64v) bound;

struct run {
    cfjit_ctx ctx;
    const char *name;
    int arity, binding, updating;
    pthread_barrier_t gate;
};

struct reader {
    struct run *run;
    int retries;
    int64_t args[CALLS][8], expected[CALLS], results[CALLS];
};

static int64_t now(clockid_t which) {
    struct timespec ts;
    CHECK(!clock_gettime(which, &ts));
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static void barrier(struct run *r) {
    int status = pthread_barrier_wait(&r->gate);
    CHECK(status == 0 || status == PTHREAD_BARRIER_SERIAL_THREAD);
}

static void bind_current(struct run *r, cfjit_bound_i64 *key) {
    char err[256];
    CHECK(!bind_entry(r->ctx, r->name, r->arity, key, err, sizeof err) && !err[0]);
}

static void *read_loop(void *arg) {
    struct reader *self = arg;
    struct run *r = self->run;
    for (int sample = -WARMUP; sample < SAMPLES; sample++) {
        cfjit_bound_i64 key;
        char err[256];
        if (r->binding) bind_current(r, &key);
        self->retries = 0;
        for (int i = 0; i < CALLS; i++) self->results[i] = INT64_MIN;
        barrier(r); /* Prepared. */
        barrier(r); /* Start. */
        for (int i = 0; i < CALLS; i++) {
            const int64_t *args = r->arity ? self->args[i] : NULL;
            int64_t *out = &self->results[i];
            int64_t rc;
            if (r->binding) {
                rc = bound(r->ctx, &key, args, r->arity, out, err, sizeof err);
                if (rc == -2 && r->updating) {
                    /* There is exactly one publication in each round. */
                    CHECK(!self->retries && *out == INT64_MIN && err[0]);
                    self->retries++;
                    bind_current(r, &key);
                    rc = bound(r->ctx, &key, args, r->arity, out, err, sizeof err);
                }
            } else {
                rc = named(r->ctx, r->name, args, r->arity, out, err, sizeof err);
            }
            if (rc || err[0]) {
                fprintf(stderr, "%s sample %d call %d returned %" PRId64 ": %.255s\n",
                        r->name, sample, i, rc, err);
                exit(1);
            }
        }
        barrier(r); /* Readers finished. */
        barrier(r); /* Controller validated the output. */
    }
    return NULL;
}

static int compare_ns(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

static void quantiles(int64_t *values, double calls) {
    qsort(values, SAMPLES, sizeof *values, compare_ns);
    printf(",%.3f,%.3f,%.3f", (values[49] + values[50]) / (2 * calls),
           values[94] / calls, values[98] / calls);
}

static void measure(const void *image, long size, const char *name, int arity,
                    int readers, int binding, int updating) {
    char err[256];
    struct run r = {.ctx = create(), .name = name, .arity = arity,
                    .binding = binding, .updating = updating};
    CHECK(r.ctx > 0);
    int64_t module = load(r.ctx, image, size, err, sizeof err);
    CHECK(module > 0);
    /* Measure contention on an already executable entry. demand.py measures
     * materialization separately, without a racing publication. */
    int64_t zeros[8] = {0}, initial = 0;
    CHECK(!named(r.ctx, name, zeros, arity, &initial, err, sizeof err));
    CHECK(initial == 101 && !err[0]);
    pthread_t threads[READERS];
    struct reader *workers = calloc((size_t)readers, sizeof *workers);
    CHECK(workers && !pthread_barrier_init(&r.gate, NULL, readers + 1));
    for (int j = 0; j < readers; j++) {
        struct reader *w = &workers[j];
        w->run = &r;
        for (int i = 0; i < CALLS; i++) {
            w->expected[i] = 101;
            for (int k = 0; k < arity; k++) {
                int64_t x = (int64_t)j * CALLS + i * 11 - k * 13;
                w->args[i][k] = x;
                w->expected[i] += (k + 1) * x;
            }
        }
        CHECK(!pthread_create(&threads[j], NULL, read_loop, w));
    }

    int64_t wall[SAMPLES], cpu[SAMPLES];
    int rebinds = 0;
    for (int sample = -WARMUP; sample < SAMPLES; sample++) {
        cfjit_bound_i64 previous;
        if (binding && updating) bind_current(&r, &previous);
        barrier(&r);
        int64_t start_cpu = now(CLOCK_PROCESS_CPUTIME_ID);
        int64_t start = now(CLOCK_MONOTONIC);
        barrier(&r);
        if (updating) {
            int64_t next = replace(r.ctx, module, image, size, err, sizeof err);
            CHECK(next > 0 && next != module);
            module = next;
        }
        barrier(&r);
        int64_t elapsed = now(CLOCK_MONOTONIC) - start;
        int64_t consumed = now(CLOCK_PROCESS_CPUTIME_ID) - start_cpu;
        if (sample >= 0) {
            wall[sample] = elapsed;
            cpu[sample] = consumed;
        }
        for (int j = 0; j < readers; j++) {
            if (sample >= 0) rebinds += workers[j].retries;
            for (int i = 0; i < CALLS; i++)
                CHECK(workers[j].results[i] == workers[j].expected[i]);
        }
        CHECK(!drain(r.ctx));
        if (binding && updating) {
            int64_t out = INT64_MIN;
            CHECK(bound(r.ctx, &previous, workers[0].args[0], arity, &out,
                        err, sizeof err) == -2 && err[0] && out == INT64_MIN);
        }
        barrier(&r);
    }
    for (int j = 0; j < readers; j++) CHECK(!pthread_join(threads[j], NULL));
    CHECK(!pthread_barrier_destroy(&r.gate));
    free(workers);
    CHECK(!close_ctx(r.ctx));
    printf("%s,%d,%d,%s,%d,%d,%d", binding ? "bound" : "named", arity, readers,
           updating ? "replace" : "stable", SAMPLES, readers * CALLS, rebinds);
    quantiles(wall, readers * CALLS);
    quantiles(cpu, readers * CALLS);
    putchar('\n');
    CHECK(!fflush(stdout));
}

int main(int argc, char **argv) {
    CHECK(argc == 3);
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    CHECK(lib);
    create = dlsym(lib, "cfjit_owner_new");
    replace = dlsym(lib, "cfjit_owner_replace");
    drain = dlsym(lib, "cfjit_owner_drain");
    close_ctx = dlsym(lib, "cfjit_close");
    load = dlsym(lib, "cfjit_load");
    named = dlsym(lib, "cfjit_call_i64v");
    bind_entry = dlsym(lib, "cfjit_bind_i64");
    bound = dlsym(lib, "cfjit_call_bound_i64v");
    CHECK(create && replace && drain && close_ctx && load && named);
    CHECK((bind_entry == NULL) == (bound == NULL));

    FILE *f = fopen(argv[2], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long size = ftell(f);
    CHECK(size > 0 && !fseek(f, 0, SEEK_SET));
    void *image = malloc((size_t)size);
    CHECK(image && fread(image, 1, (size_t)size, f) == (size_t)size && !fclose(f));
    const char *names[] = {"sum_zero", "sum_one", "sum_four", "sum_eight"};
    const int arities[] = {0, 1, 4, 8};
    puts("path,arity,readers,mode,samples,calls_per_sample,rebinds,"
         "wall_ns_p50,wall_ns_p95,wall_ns_p99,cpu_ns_p50,cpu_ns_p95,cpu_ns_p99");
    for (int k = 0; k < 4; k++)
        for (int readers = 1; readers <= READERS; readers *= READERS)
            for (int update = 0; update < 2; update++)
                for (int variant = 0; variant < (bind_entry ? 2 : 1); variant++) {
                    int binding = bind_entry ? (variant + k + update) % 2 : 0;
                    measure(image, size, names[k], arities[k], readers, binding, update);
                }
    free(image);
    CHECK(!dlclose(lib));
    return ferror(stdout) != 0;
}
