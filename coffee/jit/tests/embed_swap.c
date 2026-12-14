/* Linux pthread host for test_embed_swap.cf. Never call a raw address during a swap. */
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

struct image { void *data; int64_t size; };
static struct image read_image(const char *path) {
    FILE *f = fopen(path, "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc(n);
    CHECK(data && fread(data, 1, n, f) == (size_t)n && !fclose(f));
    return (struct image){data, n};
}

static cfjit_ctx ctx;
static int64_t provider;
static struct image next;
static _Thread_local pthread_barrier_t *gate;

static void meet(pthread_barrier_t *barrier) {
    int rc = pthread_barrier_wait(barrier);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static int64_t host_scale(int64_t x) {
    if (gate) {
        meet(gate);  /* parked inside a pinned entry */
        meet(gate);  /* release only after the busy check */
    }
    return x * 10;
}

static int64_t call(const char *name) {
    int64_t arg = 3, out;
    CHECK(!cfjit_call_i64v(ctx, name, &arg, 1, &out, NULL, 0));
    return out;
}

static void busy(void) {
    char err[96] = {0};
    CHECK(cfjit_swap(ctx, provider, next.data, next.size, err, sizeof err) == -6);
    CHECK(strstr(err, "busy"));
}

struct worker { pthread_t thread; pthread_barrier_t barrier; const char *name; };
static void *invoke(void *arg) {
    struct worker *w = arg;
    gate = &w->barrier;
    CHECK(call(w->name) == (!strcmp(w->name, "compute") ? 31 : 62));
    return NULL;
}

static void park(struct worker *w, const char *name) {
    w->name = name;
    CHECK(!pthread_barrier_init(&w->barrier, NULL, 2));
    CHECK(!pthread_create(&w->thread, NULL, invoke, w));
    meet(&w->barrier);
}

static void release(struct worker *w) {
    meet(&w->barrier);
    CHECK(!pthread_join(w->thread, NULL));
    CHECK(!pthread_barrier_destroy(&w->barrier));
}

static pthread_barrier_t start;
static void *compete(void *result) {
    meet(&start);
    *(int64_t *)result = cfjit_swap(ctx, provider, next.data, next.size, NULL, 0);
    return NULL;
}

int main(int argc, char **argv) {
    CHECK(argc == 5);
    struct image first = read_image(argv[1]), caller = read_image(argv[3]), other = read_image(argv[4]);
    next = read_image(argv[2]);
    ctx = cfjit_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    provider = cfjit_load(ctx, first.data, first.size, NULL, 0);
    int64_t old = cfjit_load(ctx, caller.data, caller.size, NULL, 0);
    CHECK(provider > 0 && old > 0 && call("run") == 62);
    int64_t (*retired)(int64_t) = cfjit_unsafe_sym(ctx, "run");
    CHECK(retired);

    /* Fork only before creating threads. Legacy replace still accepts snapshots. */
    int64_t x = 3, out;
    int64_t a = cfjit_submit_i64v(ctx, "run", &x, 1, NULL, 0);
    int64_t b = cfjit_submit_i64v(ctx, "run", &x, 1, NULL, 0);
    CHECK(a > 0 && b > 0);
    busy();
    int64_t live = cfjit_replace(ctx, old, caller.data, caller.size, NULL, 0);
    CHECK(live > 0 && !cfjit_wait(ctx, a, &out, 5000, NULL, 0) && out == 62);
    busy();
    CHECK(!cfjit_cancel(ctx, b));
    CHECK(cfjit_swap(ctx, old, caller.data, caller.size, NULL, 0) == -1);

    struct worker one, two;
    park(&one, "run"); /* exclusive cross-module call */
    busy();
    release(&one);
    park(&one, "compute");
    park(&two, "compute");
    busy();
    release(&one);
    busy();
    release(&two);

    /* Compile, link and dependency failures must all leave the old graph intact. */
    void *addr = cfjit_unsafe_sym(ctx, "compute");
    CHECK(addr && !cfjit_register(ctx, "alias", addr));
    CHECK(cfjit_swap(ctx, provider, next.data, 3, NULL, 0) == -1);
    CHECK(cfjit_swap(ctx, provider, caller.data, caller.size, NULL, 0) == -4);
    char err[128] = {0};
    CHECK(cfjit_swap(ctx, provider, other.data, other.size, err, sizeof err) == -5);
    CHECK(strstr(err, "compute") && !cfjit_unsafe_sym(ctx, "price"));
    CHECK(cfjit_unsafe_sym(ctx, "alias") == addr && call("run") == 62 && retired(3) == 62);

    /* Two writers using the same generation can publish only once. */
    pthread_t writers[2];
    int64_t results[2];
    CHECK(!pthread_barrier_init(&start, NULL, 2));
    for (int i = 0; i < 2; ++i) CHECK(!pthread_create(&writers[i], NULL, compete, &results[i]));
    for (int i = 0; i < 2; ++i) CHECK(!pthread_join(writers[i], NULL));
    CHECK(!pthread_barrier_destroy(&start));
    int win = results[0] > 0 ? 0 : 1;
    CHECK(results[win] > 0 && (results[1-win] == -6 || results[1-win] == -1));
    CHECK(cfjit_unload(ctx, provider) == -1 && !cfjit_unsafe_sym(ctx, "alias"));
    CHECK(call("run") == 260 && retired(3) == 260);

    /* Even the last retired caller must be rebound before its provider disappears. */
    CHECK(!cfjit_unload(ctx, live));
    provider = results[win];
    CHECK(cfjit_swap(ctx, provider, other.data, other.size, NULL, 0) == -5);
    CHECK(retired(3) == 260);
    uintptr_t code = (uintptr_t)cfjit_unsafe_sym(ctx, "compute");
    long page_size = sysconf(_SC_PAGESIZE);
    CHECK(code && page_size > 0);
    void *page = (void *)(code - code % page_size);
    unsigned char state;
    CHECK(!mincore(page, 1, &state));
    int64_t fresh = cfjit_swap(ctx, provider, first.data, first.size, NULL, 0);
    CHECK(fresh > 0 && fresh != provider);
    CHECK(mincore(page, 1, &state) == -1 && errno == ENOMEM);
    CHECK(cfjit_unload(ctx, provider) == -1 && cfjit_unload(ctx, fresh) == -2);
    CHECK(retired(3) == 62 && call("compute") == 31);
    CHECK(!cfjit_unload(ctx, old) && !cfjit_unload(ctx, fresh) && !cfjit_close(ctx));
    free(first.data); free(next.data); free(caller.data); free(other.data);
    puts("ok: swap");
    return 0;
}
