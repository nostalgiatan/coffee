/* Linux pthread integration for test_embed_swap.cf. No module addresses
 * are needed, even to verify that retired executable pages disappear. */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL owner line %d: %s\n", __LINE__, #expr); _Exit(1); \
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

/* Count bytes, since adjacent mappings may be merged. The only code
 * generator in this process is the JIT. */
static uintptr_t executable_bytes(void) {
    FILE *maps = fopen("/proc/self/maps", "r");
    CHECK(maps);
    uintptr_t total = 0, lo, hi;
    char line[4096], permissions[5];
    while (fgets(line, sizeof line, maps)) {
        CHECK(sscanf(line, "%" SCNxPTR "-%" SCNxPTR " %4s", &lo, &hi, permissions) == 3);
        if (!strcmp(permissions, "r-xp")) total += hi - lo;
    }
    CHECK(feof(maps) && !fclose(maps));
    return total;
}

static cfjit_ctx ctx;
static struct image first, second;
static _Thread_local pthread_barrier_t *gate;
static _Thread_local int64_t reenter, published, child_target;

static int64_t replace(int64_t id, struct image image) {
    char err[128] = {0};
    int64_t result = cfjit_owner_replace(ctx, id, image.data, image.size, err, sizeof err);
    CHECK(result > 0 || (result < 0 && err[0]));
    return result;
}

static void call(const char *name, int64_t status, int64_t want) {
    int64_t arg = 3, out = -1;
    int64_t rc = cfjit_call_i64v(ctx, name, &arg, 1, &out, NULL, 0);
    if (rc != status) {
        fprintf(stderr, "FAIL %s returned %" PRId64 ", expected %" PRId64 "\n", name, rc, status);
        _Exit(1);
    }
    CHECK(out == want);
}

static void meet(pthread_barrier_t *b) {
    int rc = pthread_barrier_wait(b);
    CHECK(!rc || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static int64_t host_scale(int64_t x) {
    if (gate) {
        meet(gate);
        meet(gate);
        gate = NULL;  /* only park the first invocation in a chain */
    }
    if (child_target) {
        /* A forked dispatch has no checked owner pin to protect its return. */
        CHECK(replace(child_target, second) == -6);
    }
    if (reenter) {
        int64_t old = reenter;
        reenter = 0;
        published = replace(old, second);
        CHECK(published > 0 && cfjit_owner_drain(ctx) == -6);
        CHECK(cfjit_close(ctx) == -6);
        call("compute", 0, 130);  /* nested call sees the new generation */
    }
    return x * 10;
}

struct worker {
    pthread_t thread;
    pthread_barrier_t barrier;
    const char *name;
    int64_t want;
};

static void *invoke(void *arg) {
    struct worker *w = arg;
    gate = &w->barrier;
    call(w->name, 0, w->want);
    return NULL;
}

static void park(struct worker *w, const char *name, int64_t want) {
    w->name = name;
    w->want = want;
    CHECK(!pthread_barrier_init(&w->barrier, NULL, 2));
    CHECK(!pthread_create(&w->thread, NULL, invoke, w));
    meet(&w->barrier);
}

static void release(struct worker *w) {
    meet(&w->barrier);
    CHECK(!pthread_join(w->thread, NULL));
    CHECK(!pthread_barrier_destroy(&w->barrier));
}

static pthread_barrier_t writers;
static void *compete(void *arg) {
    int64_t *id = arg;
    meet(&writers);
    *id = replace(*id, second);
    return NULL;
}

static int64_t race(int64_t old) {
    int64_t ids[2] = { old, old };
    pthread_t threads[2];
    CHECK(!pthread_barrier_init(&writers, NULL, 2));
    for (int i = 0; i < 2; i++) CHECK(!pthread_create(&threads[i], NULL, compete, &ids[i]));
    for (int i = 0; i < 2; i++) CHECK(!pthread_join(threads[i], NULL));
    CHECK(!pthread_barrier_destroy(&writers));
    int win = ids[0] > 0 ? 0 : 1;
    CHECK(ids[win] > 0 && (ids[1-win] == -1 || ids[1-win] == -6));
    return ids[win];
}

/* Readers racing compilation and publication may observe either body,
 * but must never see a gap in the export table or a transient busy error. */
enum { READERS = 4, ROUNDS = 32, CALLS = 16 };
static pthread_barrier_t phase;
static void *read_versions(void *unused) {
    (void)unused;
    int64_t arg = 3, out;
    for (int round = 0; round < ROUNDS; round++) {
        meet(&phase);
        for (int i = 0; i < CALLS; i++) {
            out = -1;
            CHECK(!cfjit_call_i64v(ctx, "compute", &arg, 1, &out, NULL, 0));
            CHECK(out == 31 || out == 130);
        }
        meet(&phase);
        call("compute", 0, round % 2 ? 130 : 31);
    }
    return NULL;
}

static void alternate(int64_t current) {
    pthread_t readers[READERS];
    CHECK(!pthread_barrier_init(&phase, NULL, READERS + 1));
    for (int i = 0; i < READERS; i++) CHECK(!pthread_create(&readers[i], NULL, read_versions, NULL));
    for (int round = 0; round < ROUNDS; round++) {
        meet(&phase);
        current = replace(current, round % 2 ? second : first);
        CHECK(current > 0);
        meet(&phase);
        CHECK(!cfjit_owner_drain(ctx));
    }
    for (int i = 0; i < READERS; i++) CHECK(!pthread_join(readers[i], NULL));
    CHECK(!pthread_barrier_destroy(&phase));
    printf("ok: %d racing reads across %d replacements\n", READERS * ROUNDS * CALLS, ROUNDS);
}

static void concurrent(struct image caller, struct image missing) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    uintptr_t start = executable_bytes();
    int64_t old = cfjit_load(ctx, first.data, first.size, NULL, 0);
    uintptr_t bytes = executable_bytes() - start;
    CHECK(old > 0 && bytes > 0 && !cfjit_unsafe_sym(ctx, "compute"));
    CHECK(!cfjit_unsafe_sym(ctx, "host_scale"));
    int64_t importer = cfjit_load(ctx, caller.data, caller.size, NULL, 0);
    CHECK(importer > 0);
    /* Reap before starting threads. */
    int64_t arg = 3, result = -1;
    child_target = old;
    CHECK(!cfjit_call_i64_isolated(ctx, "run", arg, &result, NULL, 0) && result == 62);
    child_target = 0;
    int64_t job = cfjit_submit_i64v(ctx, "compute", &arg, 1, NULL, 0);
    CHECK(job > 0 && replace(old, second) == -6);
    CHECK(!cfjit_cancel(ctx, job));

    struct worker a, b, live;
    cfjit_bound_i64 run_key, compute_key;
    CHECK(!cfjit_bind_i64(ctx, "run", 1, &run_key, NULL, 0));
    CHECK(!cfjit_bind_i64(ctx, "compute", 1, &compute_key, NULL, 0));
    park(&a, "run", 62);
    CHECK(!cfjit_call_bound_i64v(ctx, &run_key, &arg, 1, &result, NULL, 0) && result == 62);
    call("run", 0, 62);  /* provider calls a parallel host */
    int64_t newer = replace(old, second);
    CHECK(newer > 0 && cfjit_owner_drain(ctx) == -6);
    int64_t middle = replace(newer, first);
    CHECK(middle > 0);
    newer = replace(middle, second);
    CHECK(newer > 0 && cfjit_unload(ctx, middle) == -1);
    call("run", -6, -1);  /* this import slot still belongs to a */
    /* The caller binding is still live, but its provider slot is pinned
     * to the old graph. A provider binding itself is already stale. */
    result = -1;
    CHECK(cfjit_call_bound_i64v(ctx, &run_key, &arg, 1, &result, NULL, 0) == -6);
    CHECK(cfjit_call_bound_i64v(ctx, &compute_key, &arg, 1, &result, NULL, 0) == -2);
    CHECK(result == -1);
    call("compute", 0, 130);
    release(&a);
    CHECK(!cfjit_owner_drain(ctx) && cfjit_unload(ctx, old) == -1);
    call("run", 0, 260);
    CHECK(!cfjit_call_bound_i64v(ctx, &run_key, &arg, 1, &result, NULL, 0) && result == 260);
    old = replace(newer, first);
    CHECK(old > 0);
    park(&a, "compute", 31);
    park(&b, "compute", 31);
    CHECK(cfjit_swap(ctx, old, second.data, second.size, NULL, 0) == -6);
    CHECK(cfjit_replace(ctx, old, second.data, second.size, NULL, 0) == -6);
    CHECK(cfjit_close(ctx) == -6 && cfjit_unload(ctx, old) == -2);
    cfjit_free(ctx);
    CHECK(replace(old, (struct image){first.data, 3}) == -1);
    CHECK(replace(old, caller) == -4);
    CHECK(replace(old, missing) == -5);
    CHECK(!cfjit_owner_drain(ctx));
    call("compute", 0, 31);
    int64_t current = race(old);
    CHECK(current != old && replace(old, first) == -1);
    CHECK(cfjit_owner_drain(ctx) == -6 && cfjit_unload(ctx, old) == -2);
    CHECK(!cfjit_unsafe_sym(ctx, "compute"));
    call("compute", 0, 130);
    call("run", 0, 260);  /* direct compute readers do not own caller slots */
    park(&live, "compute", 130);
    uintptr_t both = executable_bytes();
    release(&b);
    CHECK(cfjit_owner_drain(ctx) == -6 && executable_bytes() == both);
    release(&a);
    CHECK(!cfjit_owner_drain(ctx) && executable_bytes() == both - bytes);
    CHECK(cfjit_unload(ctx, old) == -1 && cfjit_close(ctx) == -6);
    release(&live);
    call("run", 0, 260);
    CHECK(!cfjit_unload(ctx, importer));

    /* Pin more generations than the initial table capacity, then force
     * compaction while the last parked calls still own their versions. */
    struct worker parked[10];
    for (int i = 0; i < 10; i++) {
        park(&parked[i], "compute", i % 2 ? 31 : 130);
        current = replace(current, i % 2 ? second : first);
        CHECK(current > 0 && cfjit_owner_drain(ctx) == -6);
    }
    for (int i = 0; i < 10; i++) {
        release(&parked[i]);
        CHECK(cfjit_owner_drain(ctx) == (i < 9 ? -6 : 0));
    }
    reenter = replace(current, first);
    CHECK(reenter > 0);
    call("compute", 0, 31);
    CHECK(published > 0 && !cfjit_owner_drain(ctx));
    alternate(published);
    CHECK(!cfjit_close(ctx) && cfjit_owner_drain(ctx) == -1);
    CHECK(executable_bytes() == start);
}

#ifdef WRAP_CREATE
/* With the archive, hold the map coordinator between resolving the entry
 * and starting its first worker. Both ranges execute after publication. */
static _Thread_local int batch;
static pthread_barrier_t launch;
extern int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *p) {
    if (batch) {
        batch = 0;
        meet(&launch);
        meet(&launch);
    }
    return __real_pthread_create(t, attr, fn, p);
}

static void *map(void *unused) {
    (void)unused;
    int64_t in[] = {2, 3}, out[] = {-1, -1};
    batch = 1;
    CHECK(!cfjit_map_i64(ctx, "transform", in, 2, out, 2, NULL, 0));
    CHECK(!batch && out[0] == 3 && out[1] == 10);
    return NULL;
}

static void pinned_batch(void) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    int64_t id = cfjit_load(ctx, first.data, first.size, NULL, 0);
    CHECK(id > 0 && !cfjit_call_void(ctx, "clear", NULL, 0, NULL, 0));
    pthread_t thread;
    CHECK(!pthread_barrier_init(&launch, NULL, 2));
    CHECK(!pthread_create(&thread, NULL, map, NULL));
    meet(&launch);
    CHECK(replace(id, second) > 0 && cfjit_owner_drain(ctx) == -6);
    call("transform", -2, -1);
    call("compute", 0, 130);
    meet(&launch);
    CHECK(!pthread_join(thread, NULL));
    CHECK(!pthread_barrier_destroy(&launch));
    CHECK(!cfjit_owner_drain(ctx) && cfjit_unload(ctx, id) == -1);
    CHECK(!cfjit_close(ctx));
}
#endif

static void exclusive(struct image caller, struct image chain) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register(ctx, "host_scale", (void *)host_scale));
    int64_t id = cfjit_load(ctx, first.data, first.size, NULL, 0);
    CHECK(id > 0);
    struct worker w;
    park(&w, "compute", 31);
    CHECK(replace(id, second) > 0 && cfjit_owner_drain(ctx) == -6);
    call("compute", -6, -1);  /* ordinary host callback stays exclusive */
    release(&w);
    CHECK(!cfjit_owner_drain(ctx));
    call("compute", 0, 130);
    CHECK(cfjit_load(ctx, caller.data, caller.size, NULL, 0) > 0);
    CHECK(cfjit_load(ctx, chain.data, chain.size, NULL, 0) > 0);
    park(&w, "outer", 540);
    call("passthrough", -6, -1);  /* ordinary host two modules away */
    release(&w);
    CHECK(!cfjit_close(ctx));
}

/* Two shared calls pin the same importer. Only its other entry uses
 * compute. A busy unload alone would not prove the import still counts. */
static void last_importer(struct image caller, struct image missing) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    int64_t provider = cfjit_load(ctx, first.data, first.size, NULL, 0);
    int64_t importer = cfjit_load(ctx, caller.data, caller.size, NULL, 0);
    CHECK(provider > 0 && importer > 0);
    struct worker a, b;
    park(&a, "hold", 30);
    park(&b, "hold", 30);
    CHECK(replace(importer, missing) > 0);
    CHECK(replace(provider, missing) == -5);
    release(&a);
    CHECK(cfjit_owner_drain(ctx) == -6 && cfjit_unload(ctx, provider) == -2);
    CHECK(replace(provider, missing) == -5);
    call("compute", 0, 31);
    release(&b);
    CHECK(!cfjit_owner_drain(ctx) && cfjit_unload(ctx, importer) == -1);
    CHECK(!cfjit_unload(ctx, provider));
    CHECK(!cfjit_close(ctx));
    puts("ok: draining importer protects its provider until the last shared return");
}

/* Two readers stop inside the leaf, then traverse the same slots again.
 * A fresh root must check its middle image even if its own slots are new. */
static void shared_chain(struct image caller, struct image chain, struct image missing) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    uintptr_t start = executable_bytes();
    int64_t leaf = cfjit_load(ctx, first.data, first.size, NULL, 0);
    int64_t middle = cfjit_load(ctx, caller.data, caller.size, NULL, 0);
    int64_t root = cfjit_load(ctx, chain.data, chain.size, NULL, 0);
    CHECK(leaf > 0 && middle > 0 && root > 0);
    uintptr_t live = executable_bytes();
    int64_t x = 3, out = -1;
    CHECK(cfjit_map_i64(ctx, "outer", &x, 1, &out, 1, NULL, 0) == -2 && out == -1);
    struct worker a, b, fresh;
    park(&a, "outer", 144);
    park(&b, "outer", 144);
    call("run", 0, 62);
    int64_t next = replace(leaf, second);
    CHECK(next > 0 && replace(next, missing) == -5);
    call("compute", 0, 130);
    call("run", -6, -1);
    call("outer", -6, -1);
    int64_t current = replace(root, chain);
    CHECK(current > 0);
    call("outer", -6, -1);
    release(&a);
    CHECK(cfjit_owner_drain(ctx) == -6 && cfjit_unload(ctx, leaf) == -2);
    call("outer", -6, -1);
    release(&b);
    CHECK(!cfjit_owner_drain(ctx) && cfjit_unload(ctx, leaf) == -1);
    CHECK(cfjit_unload(ctx, root) == -1 && executable_bytes() == live);
    call("outer", 0, 540);

    /* Retire both importers. Only the new graph may see the updated leaf.
     * Release in reverse order with a new reader still inside its callback. */
    park(&a, "outer", 540);
    park(&b, "run", 260);
    int64_t newer = replace(next, first);
    int64_t bridge = replace(middle, caller);
    CHECK(newer > 0 && bridge > 0);
    call("outer", -6, -1);
    int64_t latest = replace(current, chain);
    CHECK(latest > 0);
    park(&fresh, "outer", 144);
    release(&b);
    CHECK(cfjit_unload(ctx, next) == -2 && cfjit_unload(ctx, middle) == -2);
    CHECK(cfjit_owner_drain(ctx) == -6);
    release(&a);
    CHECK(!cfjit_owner_drain(ctx) && executable_bytes() == live);
    CHECK(cfjit_unload(ctx, next) == -1 && cfjit_unload(ctx, middle) == -1);
    CHECK(cfjit_unload(ctx, current) == -1 && cfjit_close(ctx) == -6);
    release(&fresh);
    /* The first callback publishes and reenters compute. The second run
     * from the same outer call must still see the old leaf. */
    reenter = newer;
    call("outer", 0, 144);
    newer = published;
    CHECK(newer > 0 && !cfjit_owner_drain(ctx));
    call("outer", 0, 540);
    CHECK(cfjit_unload(ctx, newer) == -2 && cfjit_unload(ctx, bridge) == -2);
    CHECK(!cfjit_unload(ctx, latest) && !cfjit_unload(ctx, bridge));
    CHECK(!cfjit_unload(ctx, newer) && !cfjit_close(ctx) && executable_bytes() == start);
    puts("ok: shared transitive readers, stale middle, independent generations and unload");
}

/* outer -> run -> compute -> host. Return through both old frames, then
 * traverse the same slots again before the last reader returns. */
static void dependencies(struct image caller, struct image missing,
                         struct image chain, struct image bridge) {
    ctx = cfjit_owner_new();
    CHECK(ctx > 0 && !cfjit_register_parallel(ctx, "host_scale", (void *)host_scale));
    uintptr_t start = executable_bytes();
    int64_t leaf = cfjit_load(ctx, first.data, first.size, NULL, 0);
    int64_t middle = cfjit_load(ctx, caller.data, caller.size, NULL, 0);
    int64_t root = cfjit_load(ctx, chain.data, chain.size, NULL, 0);
    int64_t unrelated = cfjit_load(ctx, missing.data, missing.size, NULL, 0);
    CHECK(leaf > 0 && middle > 0 && root > 0 && unrelated > 0);
    uintptr_t live = executable_bytes();
    struct worker w;
    park(&w, "outer", 144); /* 2 * (31 + 41) */
    CHECK(replace(unrelated, missing) > 0 && cfjit_unload(ctx, unrelated) == -1);
    CHECK(!cfjit_owner_drain(ctx) && executable_bytes() == live);
    CHECK(replace(leaf, missing) == -5 && !cfjit_owner_drain(ctx));
    int64_t next = replace(leaf, second);
    CHECK(next > 0 && cfjit_owner_drain(ctx) == -6);
    uintptr_t held = executable_bytes();
    CHECK(held > live);
    /* The physical slot still points at leaf. Validation must nevertheless
     * follow the published binding through intermediate generations. */
    CHECK(replace(next, missing) == -5 && executable_bytes() == held);
    for (int i = 0; i < 4; ++i) {
        int64_t previous = next;
        next = replace(previous, i % 2 ? second : first);
        CHECK(next > 0 && replace(previous, first) == -1);
        CHECK(cfjit_owner_drain(ctx) == -6);
    }
    CHECK(executable_bytes() == held);
    int64_t cycle = replace(middle, bridge);
    CHECK(cycle > 0 && executable_bytes() > held);
    CHECK(replace(root, missing) == -5); /* bridge now needs offset */
    CHECK(cfjit_close(ctx) == -6 && cfjit_unload(ctx, leaf) == -2);
    release(&w);
    CHECK(!cfjit_owner_drain(ctx));
    CHECK(cfjit_unload(ctx, leaf) == -1 && cfjit_unload(ctx, middle) == -1);
    call("outer", 0, 817); /* 3 * (130 + 140) + 3 + 4 */

    /* The new graph contains outer -> run -> offset in the root image.
     * Replacing every member must neither recurse nor leak a cycle. */
    park(&w, "outer", 817);
    call("compute", -6, -1);  /* back edge to the root keeps this exclusive */
    /* Only the draining bridge still needs offset. Its physical slot stays
     * frozen, but validation must follow the new provider on the next edit. */
    CHECK(replace(cycle, caller) > 0);
    CHECK(replace(root, missing) == -5);
    int64_t updated = replace(root, chain);
    CHECK(updated > 0 && replace(updated, missing) == -5);
    CHECK(replace(next, first) > 0 && cfjit_owner_drain(ctx) == -6);
    release(&w);
    CHECK(!cfjit_owner_drain(ctx) && executable_bytes() == live);
    call("outer", 0, 144);
    CHECK(cfjit_unload(ctx, cycle) == -1 && cfjit_unload(ctx, root) == -1);
    CHECK(!cfjit_unload(ctx, updated));
    call("run", 0, 62);
    CHECK(!cfjit_close(ctx) && executable_bytes() == start);
    puts("ok: frozen transitive imports, repeated publication, rollback and cycle reclamation");
}

int main(int argc, char **argv) {
    CHECK(argc == 7);
    first = read_image(argv[1]);
    second = read_image(argv[2]);
    struct image caller = read_image(argv[3]), missing = read_image(argv[4]);
    ctx = cfjit_new();
    CHECK(ctx > 0 && cfjit_owner_drain(ctx) == -1);
    CHECK(!cfjit_register(ctx, "host_scale", (void *)host_scale));
    int64_t id = cfjit_load(ctx, first.data, first.size, NULL, 0);
    CHECK(id > 0 && replace(id, second) == -1 && !cfjit_close(ctx));
    struct image chain = read_image(argv[5]), bridge = read_image(argv[6]);
    shared_chain(caller, chain, missing);
    concurrent(caller, missing);
    exclusive(caller, chain);
    last_importer(caller, missing);
    dependencies(caller, missing, chain, bridge);
    free(chain.data); free(bridge.data);
#ifdef WRAP_CREATE
    pinned_batch();
    puts("ok: batch pinned before worker creation");
#endif
    free(first.data); free(second.data); free(caller.data); free(missing.data);
    puts("ok: managed owner, rollback, concurrent publication, reentry and last-pin reclamation");
    return 0;
}
