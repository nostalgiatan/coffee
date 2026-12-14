/* Link with -pthread and libcfjit.a or libcfjit.so. Use test_embed.cf's
 * arguments: ema1.cflib emb.cflib ema2.cflib embad.cflib emz.cflib. */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* A failure in any worker must fail the process, even with peers waiting. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); _Exit(1); \
} } while (0)
#define EXPECT(expr, want) do { long got_ = (expr), want_ = (want); \
    if (got_ != want_) { \
        fprintf(stderr, "FAIL line %d: %s got %ld, want %ld\n", __LINE__, #expr, got_, want_); \
        _Exit(1); \
    } \
} while (0)

/* Bound even a deadlock inside the library, a barrier or a join. */
static void timeout_handler(int sig) {
    (void)sig;
    static const char msg[] = "FAIL embed_threads timed out\n";
    ssize_t written = write(STDERR_FILENO, msg, sizeof msg - 1);
    (void)written;
    _exit(124);
}

struct artifact { char *data; long size; };
static struct artifact a1, b, a2, bad, other;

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

/* Only the two deliberately parked calls use this input. Each callback
 * has its own arrival and release, so two visits to one cannot pass. */
enum { PARK = -7 };
static sem_t entered[2], resume[2];

static void wait_for(sem_t *event) {
    struct timespec limit;
    CHECK(clock_gettime(CLOCK_REALTIME, &limit) == 0);
    limit.tv_sec += 10;
    int rc;
    do { rc = sem_timedwait(event, &limit); } while (rc && errno == EINTR);
    CHECK(rc == 0);
}

static long scale(int id, long x) {
    if (x == PARK) {
        CHECK(sem_post(&entered[id]) == 0);
        wait_for(&resume[id]);
    }
    return x * (id ? 20 : 10);
}

static long scale10(long x) { return scale(0, x); }
static long scale20(long x) { return scale(1, x); }

struct instance { cfjit_ctx ctx; long provider, caller, factor; };

static struct instance open_instance(int id) {
    char err[200];
    cfjit_ctx c = cfjit_new();
    CHECK(c > 0);
    EXPECT(cfjit_register(c, "host_scale", (void *)(id % 2 ? scale20 : scale10)), 0);
    long ma = cfjit_load(c, a1.data, a1.size, err, sizeof err);
    CHECK(ma > 0);
    long mb = cfjit_load(c, b.data, b.size, err, sizeof err);
    CHECK(mb > 0 && mb != ma);
    return (struct instance){c, ma, mb, id % 2 ? 20 : 10};
}

static void check_run(const struct instance *s, long x, long bias) {
    char err[200];
    long out = -1;
    EXPECT(cfjit_call_i64v(s->ctx, "run", &x, 1, &out, err, sizeof err), 0);
    EXPECT(out, 2 * (x * s->factor + bias));
}

static void replace_and_close(const struct instance *s) {
    char err[200];
    cfjit_ctx c = s->ctx;
    long next = cfjit_replace(c, s->provider, a2.data, a2.size, err, sizeof err);
    CHECK(next > 0 && next != s->provider);
    EXPECT(cfjit_unload(c, s->provider), 0);
    check_run(s, 3, 100);
    EXPECT(cfjit_unload(c, s->caller), 0);
    EXPECT(cfjit_unload(c, next), 0);
    EXPECT(cfjit_close(c), 0);
}

enum { WORKERS = 4, ROUNDS = 12 };
static pthread_barrier_t start;
static struct instance peers[WORKERS];

static void together(void) {
    int rc = pthread_barrier_wait(&start);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static void *stress(void *arg) {
    struct instance *s = arg;
    int id = (int)(s - peers);
    char err[200];
    for (int round = 0; round < ROUNDS; ++round) {
        together();                         /* race the very first cfjit_new too */
        *s = open_instance(id);
        together();                         /* peers stay read-only until next round */
        for (int i = 0; i < id; ++i) {
            CHECK(s->ctx != peers[i].ctx);
            CHECK(s->provider != peers[i].provider && s->provider != peers[i].caller);
            CHECK(s->caller != peers[i].provider && s->caller != peers[i].caller);
        }
        memset(err, 0, sizeof err);
        EXPECT(cfjit_load(s->ctx, bad.data, bad.size, err, sizeof err), -4);
        CHECK(memchr(err, 0, sizeof err) && strstr(err, "nothing_here"));
        for (int i = 1; i <= 128; ++i) check_run(s, id * 1000 + i, 1);
        replace_and_close(s);
    }
    return NULL;
}

static void *parked_call(void *arg) {
    check_run(arg, PARK, 1);
    return NULL;
}

static void check_busy(const struct instance *s) {
    cfjit_ctx c = s->ctx;
    char err[200];
    long x = 3, out = -1;
    EXPECT(cfjit_close(c), -6);
    EXPECT(cfjit_load(c, other.data, other.size, err, sizeof err), -6);
    EXPECT(cfjit_register(c, "extra_scale", (void *)scale10), -6);
    EXPECT(cfjit_replace(c, s->provider, a2.data, a2.size, err, sizeof err), -6);
    EXPECT(cfjit_call_i64v(c, "run", &x, 1, &out, err, sizeof err), -6);
    EXPECT(out, -1);
    EXPECT(cfjit_call_void(c, "run", &x, 1, err, sizeof err), -6);
    /* No module imports run. A dependency alone cannot explain this refusal. */
    EXPECT(cfjit_unload(c, s->caller), -2);
}

static void test_overlap(void) {
    pthread_t threads[2];
    peers[0] = open_instance(0);
    peers[1] = open_instance(1);
    CHECK(peers[0].ctx != peers[1].ctx);
    for (int i = 0; i < 2; ++i)
        CHECK(pthread_create(&threads[i], NULL, parked_call, &peers[i]) == 0);
    wait_for(&entered[0]);
    wait_for(&entered[1]);
    check_busy(&peers[0]);
    check_busy(&peers[1]);

    /* Recover one instance while the other is still inside host_scale. */
    CHECK(sem_post(&resume[0]) == 0);
    CHECK(pthread_join(threads[0], NULL) == 0);
    cfjit_ctx c = peers[0].ctx;
    char err[200];
    long x = 3;
    EXPECT(cfjit_call_void(c, "run", &x, 1, err, sizeof err), -2);
    EXPECT(cfjit_register(c, "extra_scale", (void *)scale10), 0);
    long z = cfjit_load(c, other.data, other.size, err, sizeof err);
    CHECK(z > 0);
    EXPECT(cfjit_unload(c, z), 0);
    check_run(&peers[0], 3, 1);
    replace_and_close(&peers[0]);

    /* Only the in-flight call must finish safely across free. */
    cfjit_free(peers[1].ctx);
    CHECK(sem_post(&resume[1]) == 0);
    CHECK(pthread_join(threads[1], NULL) == 0);
    EXPECT(cfjit_close(peers[1].ctx), 0);
}

int main(int argc, char **argv) {
    CHECK(argc == 6);
    struct sigaction sa = {0};
    sa.sa_handler = timeout_handler;
    CHECK(sigemptyset(&sa.sa_mask) == 0 && sigaction(SIGALRM, &sa, NULL) == 0);
    sigset_t alarms;
    CHECK(sigemptyset(&alarms) == 0 && sigaddset(&alarms, SIGALRM) == 0);
    CHECK(pthread_sigmask(SIG_UNBLOCK, &alarms, NULL) == 0);
    alarm(60);
    a1 = read_cflib(argv[1]);
    b = read_cflib(argv[2]);
    a2 = read_cflib(argv[3]);
    bad = read_cflib(argv[4]);
    other = read_cflib(argv[5]);
    for (int i = 0; i < 2; ++i) {
        CHECK(sem_init(&entered[i], 0, 0) == 0);
        CHECK(sem_init(&resume[i], 0, 0) == 0);
    }
    pthread_t workers[WORKERS];
    CHECK(pthread_barrier_init(&start, NULL, WORKERS) == 0);
    for (int i = 0; i < WORKERS; ++i)
        CHECK(pthread_create(&workers[i], NULL, stress, &peers[i]) == 0);
    for (int i = 0; i < WORKERS; ++i) CHECK(pthread_join(workers[i], NULL) == 0);
    CHECK(pthread_barrier_destroy(&start) == 0);
    test_overlap();
    for (int i = 0; i < 2; ++i) {
        CHECK(sem_destroy(&entered[i]) == 0);
        CHECK(sem_destroy(&resume[i]) == 0);
    }
    free(a1.data); free(b.data); free(a2.data); free(bad.data); free(other.data);
    alarm(0);
    puts("ok");
    return 0;
}
