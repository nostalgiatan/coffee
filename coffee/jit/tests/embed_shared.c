/* Same five arguments as test_embed.cf: ema1.cflib emb.cflib ema2.cflib embad.cflib emz.cflib.
 * Link with -pthread and libcfjit.a or libcfjit.so. */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); _Exit(1); \
} } while (0)
#define EXPECT(expr, want) do { int64_t got_ = (expr), want_ = (want); \
    if (got_ != want_) { \
        fprintf(stderr, "FAIL line %d: %s got %" PRId64 ", want %" PRId64 "\n", \
                __LINE__, #expr, got_, want_); _Exit(1); \
    } \
} while (0)

struct artifact { char *data; int64_t size; };

static struct artifact read_cflib(const char *path) {
    FILE *f = fopen(path, "rb");
    CHECK(f && fseek(f, 0, SEEK_END) == 0);
    long size = ftell(f);
    CHECK(size > 0 && fseek(f, 0, SEEK_SET) == 0);
    char *data = malloc(size);
    CHECK(data && fread(data, 1, size, f) == (size_t)size);
    CHECK(fclose(f) == 0);
    return (struct artifact){data, size};
}

static void wait_for(sem_t *event) {
    struct timespec limit;
    CHECK(clock_gettime(CLOCK_REALTIME, &limit) == 0);
    limit.tv_sec += 10;
    int rc;
    do { rc = sem_timedwait(event, &limit); } while (rc && errno == EINTR);
    CHECK(rc == 0);
}

struct call {
    cfjit_ctx ctx;
    const char *name;
    int64_t arg, want;
    pthread_t thread;
    sem_t entered, resume;
};

/* Only a callback on the worker's own thread can announce its arrival.
 * Main-thread probes never block, even if a busy call wrongly succeeds. */
static _Thread_local struct call *active;
enum { BUSY_PROBE = -7 };

static int64_t host_scale(int64_t x) {
    CHECK(x != BUSY_PROBE); /* A rejected call must never reach either callback. */
    if (active) {
        EXPECT(x, active->arg);
        CHECK(sem_post(&active->entered) == 0);
        wait_for(&active->resume);
    }
    return x * 10;
}

/* Resolve embad's import with a distinct, unmarked host function. */
static int64_t ordinary_scale(int64_t x) { return host_scale(x) * 2; }

static void check_call(cfjit_ctx h, const char *name, int64_t x, int64_t status, int64_t want) {
    char err[200];
    int64_t out = -1;
    int64_t rc = cfjit_call_i64v(h, name, &x, 1, &out, err, sizeof err);
    if (rc != status || out != want) {
        fprintf(stderr, "FAIL %s(%" PRId64 "): status %" PRId64 ", out %" PRId64
                ", want %" PRId64 ", %" PRId64 "\n", name, x, rc, out, status, want);
        _Exit(1);
    }
}

static void *worker(void *arg) {
    active = arg;
    check_call(active->ctx, active->name, active->arg, 0, active->want);
    return NULL;
}

static void park(struct call *call) {
    CHECK(sem_init(&call->entered, 0, 0) == 0);
    CHECK(sem_init(&call->resume, 0, 0) == 0);
    CHECK(pthread_create(&call->thread, NULL, worker, call) == 0);
    wait_for(&call->entered);
}

static void finish(struct call *call) {
    CHECK(sem_post(&call->resume) == 0);
    CHECK(pthread_join(call->thread, NULL) == 0);
    CHECK(sem_destroy(&call->entered) == 0);
    CHECK(sem_destroy(&call->resume) == 0);
}

static void check_readers(cfjit_ctx h, int64_t provider, struct artifact caller, struct artifact next) {
    char err[200];
    check_call(h, "broken", BUSY_PROBE, -6, -1);
    EXPECT(cfjit_register(h, "extra", (void *)ordinary_scale), -6);
    EXPECT(cfjit_register_parallel(h, "extra_parallel", (void *)host_scale), -6);
    EXPECT(cfjit_load(h, caller.data, caller.size, err, sizeof err), -6);
    EXPECT(cfjit_replace(h, provider, next.data, next.size, err, sizeof err), -6);
    /* No importer of compute has been loaded yet. */
    EXPECT(cfjit_unload(h, provider), -2);
    EXPECT(cfjit_close(h), -6);
}

int main(int argc, char **argv) {
    CHECK(argc == 6);
    sigset_t alarms;
    CHECK(signal(SIGALRM, SIG_DFL) != SIG_ERR);
    CHECK(sigemptyset(&alarms) == 0 && sigaddset(&alarms, SIGALRM) == 0);
    CHECK(pthread_sigmask(SIG_UNBLOCK, &alarms, NULL) == 0);
    alarm(60); /* Also bound a deadlock inside a library call or join. */
    struct artifact a1 = read_cflib(argv[1]), b = read_cflib(argv[2]), a2 = read_cflib(argv[3]);
    struct artifact bad = read_cflib(argv[4]), z = read_cflib(argv[5]);
    char err[200];
    cfjit_ctx h = cfjit_new();
    CHECK(h > 0);
    EXPECT(cfjit_register_parallel(h, "host_scale", (void *)host_scale), 0);
    EXPECT(cfjit_register(h, "nothing_here", (void *)ordinary_scale), 0);
    int64_t provider = cfjit_load(h, a1.data, a1.size, err, sizeof err);
    CHECK(provider > 0);
    EXPECT(cfjit_register_parallel(h, "module_alias", cfjit_unsafe_sym(h, "compute")), -1);
    CHECK(cfjit_load(h, bad.data, bad.size, err, sizeof err) > 0);
    CHECK(cfjit_load(h, z.data, z.size, err, sizeof err) > 0);

    /* The unmarked callback excludes both another writer and safe readers. */
    struct call plain = {.ctx = h, .name = "broken", .arg = 2, .want = 40};
    park(&plain);
    int64_t x = 3, y = 42;
    EXPECT(cfjit_map_i64(h, "other", &x, 1, &y, 1, err, sizeof err), -6);
    EXPECT(y, 42);
    check_call(h, "broken", BUSY_PROBE, -6, -1);
    check_call(h, "compute", BUSY_PROBE, -6, -1);
    check_call(h, "other", BUSY_PROBE, -6, -1);
    finish(&plain);

    struct call first = {.ctx = h, .name = "compute", .arg = 4, .want = 41};
    struct call second = {.ctx = h, .name = "compute", .arg = 5, .want = 51};
    park(&first);
    park(&second);
    check_readers(h, provider, b, a2);
    finish(&first);
    check_readers(h, provider, b, a2);
    finish(&second);

    check_call(h, "broken", 3, 0, 60);
    check_call(h, "other", 3, 0, 3);
    int64_t caller = cfjit_load(h, b.data, b.size, err, sizeof err);
    CHECK(caller > 0);
    int64_t next = cfjit_replace(h, provider, a2.data, a2.size, err, sizeof err);
    CHECK(next > 0 && next != provider);
    EXPECT(cfjit_unload(h, provider), 0);
    check_call(h, "compute", 3, 0, 130);
    check_call(h, "run", 3, 0, 260);
    EXPECT(cfjit_unload(h, caller), 0);
    EXPECT(cfjit_unload(h, next), 0);
    EXPECT(cfjit_close(h), 0);
    free(a1.data); free(b.data); free(a2.data); free(bad.data); free(z.data);
    alarm(0);
    puts("ok");
    return 0;
}
