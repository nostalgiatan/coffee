/* Two libcfjit contexts offer different host_scale functions to the same modules.
 * argv: a1.cflib b.cflib a2.cflib bad.cflib other.cflib */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cfjit.h"

static cfjit_ctx executing;
static long executing_module;
static cfjit_scope active;
static long host_scale(long x) {
    if (active) {
        cfjit_scope token = active;
        active = 0; /* Limit recursion even if the runtime guard breaks. */
        int64_t result = 17;
        if (cfjit_scope_i64_1(token, x, &result) != -6 || result != 17) return -7;
        if (cfjit_scope_revoke(token) != -6) return -8;
        if (cfjit_direct_i64_1(token, x, &result) != -6 || result != 17) return -9;
    }
    if (executing) {
        /* Both trusted and isolated callbacks must keep their return address valid. */
        if (cfjit_unload(executing, executing_module) != -2) return -1;
        if (cfjit_replace(executing, executing_module, NULL, 0, NULL, 0) != -6) return -2;
        if (cfjit_close(executing) != -6) return -4;
        long result = 0;
        if (cfjit_call_i64v(executing, "compute", &x, 1, &result, NULL, 0) != -6) return -5;
        cfjit_free(executing);
        if (!cfjit_unsafe_sym(executing, "compute")) return -3;
    }
    return x * 10;
}

static void callback_scope(cfjit_scope token, void *p) {
    int64_t *out = p;
    active = token;
    if (cfjit_scope_i64_1(token, 3, out) || active) *out = -1;
    if (*out == -1) return;
    int64_t expected = *out;
    active = token;
    if (cfjit_direct_i64_1(token, 3, out) || active || *out != expected) *out = -1;
}
static long peer_scale(long x) { return x * 20; }

typedef long (*unary)(long);

static int calls_match(cfjit_ctx ctx, long expected) {
    unary compute = (unary)cfjit_unsafe_sym(ctx, "compute");
    unary run = (unary)cfjit_unsafe_sym(ctx, "run");
    return compute && run && compute(3) == expected && run(3) == 2 * expected;
}

static char *slurp(const char *path, long *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(90); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*n + 1);
    if (fread(b, 1, *n, f) != (size_t)*n) exit(91);
    fclose(f);
    return b;
}

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

/* Leave just one context slot available, then try both expired handles against its new owner. */
static int test_reuse(const char *other, long n) {
    char err[200];
    cfjit_ctx contexts[16];
    for (int i = 0; i < 16; ++i) {
        contexts[i] = cfjit_new();
        CHECK(contexts[i] > 0);
        for (int j = 0; j < i; ++j) CHECK(contexts[i] != contexts[j]);
    }
    CHECK(cfjit_new() == 0);
    cfjit_ctx old = contexts[0];
    long expired = cfjit_load(old, other, n, err, sizeof err);
    CHECK(expired > 0);
    cfjit_free(old);

    cfjit_ctx fresh = cfjit_new();
    CHECK(fresh > 0);
    for (int i = 0; i < 16; ++i) CHECK(fresh != contexts[i]);
    CHECK(cfjit_unsafe_sym(fresh, "other") == NULL);
    long current = cfjit_load(fresh, other, n, err, sizeof err);
    CHECK(current > 0 && current != expired);
    CHECK(cfjit_replace(fresh, expired, other, n, err, sizeof err) == -1);
    CHECK(cfjit_unload(fresh, expired) == -1);

    CHECK(cfjit_unsafe_sym(old, "other") == NULL);
    CHECK(cfjit_register(old, "host_scale", (void *)host_scale) == -1);
    CHECK(cfjit_load(old, other, n, err, sizeof err) == -1);
    CHECK(cfjit_replace(old, current, other, n, err, sizeof err) == -1);
    CHECK(cfjit_unload(old, current) == -1);
    long out = -1;
    err[0] = 0;
    CHECK(cfjit_call_i64_isolated(old, "other", 7, &out, err, sizeof err) == -1);
    CHECK(out == -1 && err[0] != 0);
    CHECK(cfjit_run_i64_isolated(old, other, n, "other", 7, &out, err, sizeof err) == -1);
    CHECK(out == -1);
    cfjit_free(old);                              /* must not close fresh */
    CHECK(cfjit_new() == 0);
    CHECK(cfjit_register(fresh, "host_scale", (void *)host_scale) == 0);
    CHECK(cfjit_call_i64_isolated(fresh, "other", 7, &out, err, sizeof err) == 0);
    CHECK(out == 7 && err[0] == 0);
    CHECK(cfjit_unload(fresh, current) == 0);
    cfjit_free(fresh);
    for (int i = 1; i < 16; ++i) cfjit_free(contexts[i]);
    return 0;
}

/* The first "other" owns the export. Keep it and a distinct high-slot export
 * while growing past 8/16/32 slots and compacting back down to 8. */
static int test_module_table(const char *other, long n, const char *a1, long na) {
    char err[200];
    long ids[32], out;
    cfjit_ctx c = cfjit_new();
    CHECK(c > 0 && cfjit_register(c, "host_scale", (void *)host_scale) == 0);
    ids[0] = cfjit_load(c, other, n, err, sizeof err);
    unary first = (unary)cfjit_unsafe_sym(c, "other");
    CHECK(ids[0] > 0 && first);
    for (int i = 1; i < 32; ++i) {
        ids[i] = cfjit_load(c, other, n, err, sizeof err);
        CHECK(ids[i] > 0);
    }
    long tail = cfjit_load(c, a1, na, err, sizeof err);
    unary compute = (unary)cfjit_unsafe_sym(c, "compute");
    CHECK(tail > 0 && compute);

    long stale = ids[15];
    CHECK(cfjit_unload(c, stale) == 0);
    ids[15] = cfjit_load(c, other, n, err, sizeof err);
    CHECK(ids[15] > 0 && cfjit_unload(c, stale) == -1);
    /* Punch alternating holes, leaving 17, 9, 5, 3, then 2 live modules. */
    for (int step = 1; step < 32; step *= 2) {
        for (int i = step; i < 32; i += 2 * step)
            CHECK(cfjit_unload(c, ids[i]) == 0);
        CHECK((unary)cfjit_unsafe_sym(c, "other") == first && first(7) == 7);
        CHECK((unary)cfjit_unsafe_sym(c, "compute") == compute && compute(3) == 31);
        CHECK(cfjit_call_i64_isolated(c, "other", 7, &out, err, sizeof err) == 0 && out == 7);
        CHECK(cfjit_call_i64_isolated(c, "compute", 3, &out, err, sizeof err) == 0 && out == 31);
    }
    long arg = 3;
    CHECK(cfjit_call_i64v_isolated(c, "compute", NULL, 0, &out, err, sizeof err) == -2);
    CHECK(cfjit_call_void_isolated(c, "compute", &arg, 1, err, sizeof err) == -2);
    CHECK(cfjit_unload(c, tail) == 0 && cfjit_unsafe_sym(c, "compute") == NULL);
    CHECK(cfjit_unload(c, ids[0]) == 0 && cfjit_unsafe_sym(c, "other") == NULL);
    cfjit_free(c);
    return 0;
}

int main(int argc, char **argv) {
    CHECK(argc == 6);
    long n1, n2, n3, n4, n5;
    char *a1 = slurp(argv[1], &n1), *b = slurp(argv[2], &n2), *a2 = slurp(argv[3], &n3), *bad = slurp(argv[4], &n4), *other = slurp(argv[5], &n5);
    char err[200];
    cfjit_ctx c = cfjit_new();
    cfjit_ctx peer = cfjit_new();
    CHECK(c > 0 && peer > 0 && peer != c);
    CHECK(cfjit_register(c, "host_scale", (void *)host_scale) == 0);
    CHECK(cfjit_register(c, "host_scale", (void *)host_scale) == -1);
    CHECK(cfjit_register(peer, "host_scale", (void *)peer_scale) == 0);
    /* a module that calls a name nobody offers is refused with the name */
    long r = cfjit_load(c, bad, n4, err, sizeof err);
    CHECK(r == -4);
    CHECK(strstr(err, "nothing_here") != NULL);
    long ma = cfjit_load(c, a1, n1, err, sizeof err);
    CHECK(ma > 0);
    unary compute = (unary)cfjit_unsafe_sym(c, "compute");
    CHECK(compute != NULL);
    CHECK(compute(3) == 31);
    int64_t scoped = 0;
    CHECK(!cfjit_with_scope(c, ma, "compute", cfjit_scope_i64(1), callback_scope, &scoped, err, sizeof err));
    CHECK(scoped == 31);
    executing = c;
    executing_module = ma;
    long result = 0;
    CHECK(cfjit_call_i64_isolated(c, "compute", 3, &result, err, sizeof err) == 0);
    CHECK(result == 31);
    long input = 4;
    CHECK(cfjit_call_i64v(c, "compute", &input, 1, &result, err, sizeof err) == 0 && result == 41);
    executing = 0;
    CHECK(cfjit_register(peer, "foreign", (void *)compute) == -1);
    CHECK(cfjit_unsafe_sym(peer, "foreign") == NULL);
    long mb = cfjit_load(c, b, n2, err, sizeof err);
    CHECK(mb > 0 && mb != ma);
    unary run = (unary)cfjit_unsafe_sym(c, "run");
    CHECK(run && run(3) == 62);
    CHECK(cfjit_unsafe_sym(c, "no_such") == NULL);

    /* The peer must supply its own compute, even though c already exports it. */
    CHECK(cfjit_load(peer, b, n2, err, sizeof err) == -4);
    CHECK(strstr(err, "compute") != NULL);
    long pa = cfjit_load(peer, a1, n1, err, sizeof err);
    CHECK(pa > 0);
    long pb = cfjit_load(peer, b, n2, err, sizeof err);
    CHECK(pb > 0 && pb != pa);
    CHECK(calls_match(c, 31) && calls_match(peer, 61));
    CHECK(cfjit_replace(c, pa, a2, n3, err, sizeof err) == -1);
    CHECK(cfjit_unload(peer, mb) == -1);
    CHECK(pa != ma && pa != mb && pb != ma && pb != mb);
    CHECK(calls_match(c, 31) && calls_match(peer, 61));

    /* b calls into a: a cannot go yet */
    CHECK(cfjit_unload(c, ma) == -2);
    /* replace a by a version that adds 100; b's call is rebound, the old code stays mapped */
    long ma2 = cfjit_replace(c, ma, a2, n3, err, sizeof err);
    CHECK(ma2 > 0 && ma2 != ma);
    CHECK(run(3) == 260);
    CHECK(compute(3) == 31);                       /* the old address still works until it is freed */
    unary compute2 = (unary)cfjit_unsafe_sym(c, "compute");
    CHECK(compute2 && compute2 != compute && compute2(3) == 130);
    CHECK(cfjit_unload(c, ma) == 0);               /* the retired module */
    CHECK(calls_match(peer, 61));
    /* a replacement that lacks what b calls is refused and changes nothing */
    CHECK(cfjit_register(c, "alias", (void *)compute2) == 0);
    long ma3 = cfjit_replace(c, ma2, other, n5, err, sizeof err);
    CHECK(ma3 == -5);
    CHECK(cfjit_unsafe_sym(c, "alias") == (void *)compute2);
    CHECK(strstr(err, "compute") != NULL);
    CHECK(run(3) == 260);
    CHECK(cfjit_unsafe_sym(c, "other") == NULL);
    long pa2 = cfjit_replace(peer, pa, a2, n3, err, sizeof err);
    CHECK(pa2 > 0 && pa2 != pa && pa2 != ma2);
    CHECK(cfjit_unload(peer, pa) == 0);
    CHECK(calls_match(c, 130) && calls_match(peer, 160));

    CHECK(cfjit_unload(c, ma2) == -2);
    CHECK(cfjit_unload(c, mb) == 0);
    CHECK(cfjit_unload(c, ma2) == 0);
    CHECK(cfjit_unsafe_sym(c, "compute") == NULL);
    CHECK(calls_match(peer, 160));
    /* Reload in the same context, then close it with live code still mapped. */
    long again = cfjit_load(c, a1, n1, err, sizeof err);
    CHECK(again > 0 && again != ma && again != mb && again != ma2);
    CHECK(cfjit_replace(c, ma, a2, n3, err, sizeof err) == -1);
    CHECK(cfjit_unload(c, ma2) == -1);
    unary reloaded = (unary)cfjit_unsafe_sym(c, "compute");
    CHECK(reloaded && reloaded(3) == 31);
    cfjit_free(c);
    CHECK(calls_match(peer, 160));
    /* Retiring a caller must not let its provider disappear. */
    unary retired = (unary)cfjit_unsafe_sym(peer, "run");
    long replacement = cfjit_replace(peer, pb, other, n5, err, sizeof err);
    CHECK(replacement > 0);
    CHECK(cfjit_unload(peer, pa2) == -2);
    CHECK(cfjit_replace(peer, pa2, other, n5, err, sizeof err) == -5);
    CHECK(retired && retired(3) == 320);
    long newer = cfjit_replace(peer, pa2, a1, n1, err, sizeof err);
    CHECK(newer > 0 && retired(3) == 122);
    CHECK(cfjit_unload(peer, newer) == -2);
    CHECK(cfjit_unload(peer, replacement) == 0);
    CHECK(cfjit_unload(peer, pb) == 0);
    CHECK(cfjit_unload(peer, newer) == 0);
    CHECK(cfjit_unload(peer, pa2) == 0);
    cfjit_free(peer);
    if (test_reuse(other, n5)) return 1;
    if (test_module_table(other, n5, a1, n1)) return 1;
    free(a1); free(b); free(a2); free(bad); free(other);
    printf("ok\n");
    return 0;
}
