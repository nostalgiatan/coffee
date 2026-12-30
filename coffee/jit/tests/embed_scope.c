/* Link to the threaded runtime and pass tests/fixtures/bound_fixture.cf
 * compiled for the current target. */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "embed_scope.c:%d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

struct state {
    cfjit_ctx ctx;
    cfjit_scope outer;
    int64_t module, size;
    const void *image;
};

static void rejected(cfjit_scope token) {
    int64_t x = 51;
    cfjit_i64_nullary zero = cfjit_i64_nullary_from_scope(token);
    CHECK(cfjit_i64_nullary_call(zero, &x) == -2 && x == 51);
    CHECK(cfjit_scope_i64_0(token, &x) == -2 && x == 51);
    CHECK(cfjit_direct_i64_0(token, &x) == -2 && x == 51);
    CHECK(cfjit_scope_i64v(token, NULL, 0, &x) == -2 && x == 51);
    CHECK(cfjit_scope_batch_i64(token, NULL, 0, 1, &x) == -2 && x == 51);
    CHECK(cfjit_scope_batch_i64(token, NULL, 0, INT64_MAX, &x) == -2 && x == 51);
    CHECK(cfjit_scope_revoke(token) == -2);
}

#ifdef _WIN32
static DWORD WINAPI foreign(void *p)
#else
static void *foreign(void *p)
#endif
{
    rejected(((struct state *)p)->outer);
    return 0;
}

static void nested(cfjit_scope token, void *p) {
    struct state *state = p;
    int64_t out = 1;
    rejected(state->outer);
    CHECK(cfjit_scope_i64_0(token, NULL) == -1);
    CHECK(cfjit_direct_i64_0(token, NULL) == -1);
    CHECK(cfjit_direct_i64_1(token, 0, &out) == -2 && out == 1);
    CHECK(cfjit_scope_i64_1(token, 0, &out) == -2 && out == 1);
    CHECK(cfjit_scope_batch_i64(token, NULL, 0, 1, NULL) == -1);
    CHECK(cfjit_scope_batch_i64(token, NULL, 0, 0, &out) == -1 && out == 1);
    CHECK(cfjit_scope_batch_i64(token, NULL, 0, INT64_MAX / 8 + 1, &out) == -1 && out == 1);
    CHECK(cfjit_scope_batch_i64(token, NULL, 1, 1, &out) == -2 && out == 1);
    int64_t dst[38];
    for (int n = 1; n <= 37; ++n) {
        dst[n] = 99;
        CHECK(!cfjit_scope_batch_i64(token, n % 2 ? NULL : dst, 0, n, dst));
        CHECK(dst[n] == 99);
        for (int i = 0; i < n; ++i) CHECK(dst[i] == -9000000001LL);
    }
    CHECK(!cfjit_scope_i64v(token, NULL, 0, &out) && out == -9000000001LL);
    CHECK(!cfjit_scope_revoke(token));
    rejected(token);
}

static void outer(cfjit_scope token, void *p) {
    struct state *s = p;
    s->outer = token;
    /* A shared reader blocks an exclusive scope, including nested calls. */
    CHECK(cfjit_with_scope(s->ctx, s->module, "bump", cfjit_scope_i64(1), nested, s, NULL, 0) == -6);
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, foreign, p, 0, NULL);
    CHECK(thread && WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
    CHECK(CloseHandle(thread));
#else
    pthread_t thread;
    CHECK(!pthread_create(&thread, NULL, foreign, p));
    CHECK(!pthread_join(thread, NULL));
#endif
    CHECK(!cfjit_with_scope(s->ctx, s->module, "zero", cfjit_scope_i64(0), nested, s, NULL, 0));
    int64_t out = 51;
    CHECK(cfjit_scope_i64v(token, NULL, 1, &out) == -2 && out == 51);
    CHECK(!cfjit_scope_i64v(token, NULL, 0, &out) && out == -9000000001LL);
    CHECK(cfjit_close(s->ctx) == -6);
}

static void replace(cfjit_scope token, void *p) {
    struct state *s = p;
    cfjit_i64_unary bump = cfjit_i64_unary_from_scope(token);
    int64_t x = 3, value = -1;
    CHECK(!cfjit_scope_i64v(token, &x, 1, &value) && value == 3);
    int64_t next = cfjit_owner_replace(s->ctx, s->module, s->image, s->size, NULL, 0);
    CHECK(next > 0 && next != s->module && cfjit_owner_drain(s->ctx) == -6);
    s->module = next;
    int64_t args[] = {2, 4, 8}, out[] = {3, 3, 3};
    CHECK(cfjit_scope_batch_i64(token, args, 1, 0, out) == -1);
    CHECK(cfjit_scope_batch_i64(token, args, 1, INT64_MAX, out) == -1);
    CHECK(cfjit_scope_batch_i64(token, args, 1, 3, args) == -1);
    CHECK(out[0] == 3 && out[1] == 3 && out[2] == 3);
    CHECK(!cfjit_scope_batch_i64(token, args, 1, 3, out));
    CHECK(out[0] == 5 && out[1] == 9 && out[2] == 17);
    CHECK(!cfjit_scope_i64_1(token, 1, &value) && value == 18);
    CHECK(!cfjit_i64_unary_call(bump, 2, &value) && value == 20);
    CHECK(!cfjit_direct_i64_1(token, 3, &value) && value == 23);
}

static void callable(cfjit_scope token, void *p) {
    cfjit_i64_binary add = cfjit_i64_binary_from_scope(token);
    *(cfjit_i64_binary *)p = add;
    int64_t out = 77;
    double d = 9.0;
    CHECK(cfjit_f64_binary_call(cfjit_f64_binary_from_scope(token), 1., 2., &d) == -2 && d == 9.);
    CHECK(cfjit_scope_i64v(token, NULL, 258, &out) == -2 && out == 77);
    CHECK(cfjit_i64_binary_call(add, 2, 3, NULL) == -1);
    CHECK(cfjit_direct_i64_2(token, 2, 3, NULL) == -1);
    CHECK(cfjit_direct_f64_2(token, 2., 3., &d) == -2 && d == 9.);
    CHECK(cfjit_scope_batch_i64(token, NULL, INT64_MIN, 0, &out) == -2 && out == 77);
    int64_t span[] = {11, 12, 13, 14, 15, 16};
    CHECK(cfjit_scope_batch_i64(token, span, 2, INT64_MAX / 16 + 1, &out) == -1 && out == 77);
    CHECK(cfjit_scope_batch_i64(token, span + 1, 2, 2, span) == -1 && span[0] == 11);
    CHECK(cfjit_scope_batch_i64(token, span, 2, 2, span + 3) == -1 && span[3] == 14);
    CHECK(!cfjit_scope_batch_i64(token, span, 2, 2, span + 4) && span[4] == 23 && span[5] == 27);
    CHECK(!cfjit_scope_batch_i64(token, span + 2, 2, 2, span) && span[0] == 27 && span[1] == 50);
    CHECK(!cfjit_i64_binary_call(add, 40, 2, &out) && out == 42);
    CHECK(!cfjit_scope_revoke(token));
    CHECK(cfjit_i64_binary_call(add, 2, 3, &out) == -2 && out == 42);
    CHECK(cfjit_direct_i64_2(token, 2, 3, &out) == -2 && out == 42);
}

struct binary_reference {
    cfjit_ctx ctx;
    cfjit_bound_i64 key;
};

/* The bound path always executes the guest. Cross-check all three
 * scoped paths against it, including modulo overflow and in-place rows. */
static void compare_pair(cfjit_scope token, void *p) {
    struct binary_reference *ref = p;
    int64_t args[] = {INT64_MIN, -1, INT64_MAX, 3, 1, INT64_MIN, -4, 11,
                      0, 0, INT64_MAX, INT64_MIN, 13, -21};
    int64_t batch[7], guest, scalar;
    CHECK(!cfjit_scope_batch_i64(token, args, 2, 7, batch));
    CHECK(cfjit_scope_batch_i64(token, args, 2, 7, args + 1) == -1);
    for (int i = 0; i < 7; ++i) {
        int64_t *pair = args + 2*i;
        CHECK(!cfjit_call_bound_i64v(ref->ctx, &ref->key, pair, 2, &guest, NULL, 0));
        CHECK(guest == batch[i]);
        CHECK(!cfjit_direct_i64_2(token, pair[0], pair[1], &scalar) && scalar == guest);
        CHECK(!cfjit_scope_i64v(token, pair, 2, &scalar) && scalar == guest);
        CHECK(!cfjit_scope_batch_i64(token, pair, 2, 1, pair + 1) && pair[1] == guest);
    }
    /* Exercise the unswitched loops beyond a vector block, including an
     * odd tail. The guest reference is independent of the scope plan. */
    int64_t input[2 * 65], results[67];
    for (int i = 0; i < 130; ++i)
        input[i] = (int64_t)((uint64_t)i * UINT64_C(11400714819323198485));
    results[0] = 42;
    results[66] = 17;
    CHECK(!cfjit_scope_batch_i64(token, input, 2, 65, results + 1));
    CHECK(results[0] == 42 && results[66] == 17);
    for (int i = 0; i < 65; ++i) {
        CHECK(!cfjit_call_bound_i64v(ref->ctx, &ref->key, input + 2*i, 2, &guest, NULL, 0));
        CHECK(results[i+1] == guest);
    }
}

static void counted_pair(cfjit_scope token, void *p) {
    (void)p;
    int64_t args[] = {4, 5, -6, 7}, out[2];
    CHECK(!cfjit_direct_i64_2(token, 2, 3, out) && out[0] == 6);
    CHECK(!cfjit_scope_i64v(token, args, 2, out) && out[0] == 20);
    CHECK(!cfjit_scope_batch_i64(token, args, 2, 2, out));
    CHECK(out[0] == 20 && out[1] == -42);
}

static void check_int_rows(cfjit_scope token, void *p) {
    int n = *(int *)p;
    int64_t args[24], out[3], scalar;
    for (int i = 0; i < 3 * n; ++i) args[i] = i - 11;
    CHECK(!cfjit_scope_batch_i64(token, args, n, 3, out));
    for (int i = 0; i < 3; ++i) {
        CHECK(!cfjit_scope_i64v(token, args + i * n, n, &scalar));
        CHECK(scalar == out[i]);
        if (n >= 3) {
            /* Check the scalar gate and the Coffee batch loop against the
             * fixture, including arguments passed on the Win64 stack. */
            int64_t expected = 0;
            for (int j = 0; j < n; ++j) {
                int64_t x = args[i*n+j];
                expected = n == 8 ? expected * 10 + x : expected + (j+1) * x;
            }
            CHECK(out[i] == expected);
            CHECK(!cfjit_scope_batch_i64(token, args + i*n, n, 1, args + i*n + n-1));
            CHECK(args[i*n + n-1] == expected);
        }
        if (!n) CHECK(!cfjit_direct_i64_0(token, &scalar));
        if (n == 1) CHECK(!cfjit_direct_i64_1(token, args[i], &scalar));
        if (n == 2) CHECK(!cfjit_direct_i64_2(token, args[2*i], args[2*i+1], &scalar));
        CHECK(scalar == out[i]);
    }
}

static void check_float_rows(cfjit_scope token, void *p) {
    int n = *(int *)p;
    double args[12], out[3], scalar;
    for (int i = 0; i < 3 * n; ++i) args[i] = 0.25 * i - 1;
    if (n) {
        CHECK(cfjit_scope_batch_f64(token, args, n, 2, args) == -1 && args[0] == -1.);
        CHECK(cfjit_scope_batch_f64(token, args, n, INT64_MAX / 8 / n + 1, out) == -1);
    }
    CHECK(!cfjit_scope_batch_f64(token, n ? args : NULL, n, 3, out));
    for (int i = 0; i < 3; ++i) {
        CHECK(!cfjit_scope_f64v(token, n ? args + i * n : NULL, n, &scalar));
        CHECK(scalar == out[i]);
        if (!n) CHECK(!cfjit_direct_f64_0(token, &scalar));
        if (n == 1) CHECK(!cfjit_direct_f64_1(token, args[i], &scalar));
        if (n == 2) CHECK(!cfjit_direct_f64_2(token, args[2*i], args[2*i+1], &scalar));
        CHECK(scalar == out[i]);
        if (n == 2) {
            cfjit_f64_binary sub = cfjit_f64_binary_from_scope(token);
            CHECK(!cfjit_f64_binary_call(sub, args[i*2], args[i*2+1], &scalar));
            CHECK(scalar == out[i]);
        }
        if (n) {
            /* A single result may overwrite the last input of this row. */
            double *last = args + (i + 1) * n - 1;
            CHECK(!cfjit_scope_batch_f64(token, args + i*n, n, 1, last));
            CHECK(*last == out[i]);
        }
    }
    if (n == 1) {
        /* fp1 is an identity. No conversion may canonicalize its bits. */
        const uint64_t bits[] = {UINT64_C(0x8000000000000000), 1,
                                 UINT64_C(0x7ff800000000cafe)};
        memcpy(args, bits, sizeof bits);
        CHECK(!cfjit_scope_batch_f64(token, args, 1, 3, out));
        CHECK(!memcmp(out, bits, sizeof bits));
    }
}

static void digits(cfjit_scope token, void *p) {
    (void)p;
    int64_t out = -1;
    CHECK(cfjit_scope_i64v(token, NULL, 8, &out) == -1 && out == -1);
    CHECK(cfjit_scope_i64v(token, NULL, INT64_MAX, &out) == -2 && out == -1);
    CHECK(!cfjit_scope_i64_8(token, 1, 2, 3, 4, 5, 6, 7, 8, &out) && out == 12345678);
}

static void floating(cfjit_scope token, void *p) {
    struct state *s = p;
    double args[] = {1.25, -0.5, 4.0, 0.125}, value = 0;
    CHECK(!cfjit_scope_f64v(token, args, 4, &value) && value == 7.125);
    CHECK(cfjit_scope_f64v(token, NULL, 4, &value) == -1 && value == 7.125);
    CHECK(cfjit_scope_f64_2(token, 1., 2., &value) == -2 && value == 7.125);
    CHECK(!cfjit_scope_f64_4(token, 3., 1., 0.5, -2., &value) && value == -1.);
    int64_t out = 99, input[4] = {0};
    CHECK(cfjit_scope_i64v(token, input, 4, &out) == -2 && out == 99);
    /* Revoking the inner integer frame must restore the floating frame.
     * Entering again after revocation must not revive the outer token. */
    s->outer = token;
    CHECK(!cfjit_with_scope(s->ctx, s->module, "zero", cfjit_scope_i64(0), nested, s, NULL, 0));
    CHECK(!cfjit_scope_batch_f64(token, args, 4, 1, &value) && value == 7.125);
    CHECK(!cfjit_scope_revoke(token));
    CHECK(!cfjit_with_scope(s->ctx, s->module, "zero", cfjit_scope_i64(0), nested, s, NULL, 0));
    CHECK(cfjit_scope_batch_f64(token, args, 4, 1, &value) == -2 && value == 7.125);
}

static void effect_rows(cfjit_scope token, void *p) {
    (void)p;
    int64_t results[37];
    CHECK(!cfjit_scope_i64v(token, NULL, 0, results));
    CHECK(!cfjit_scope_batch_i64(token, NULL, 0, 36, results + 1));
    for (int i = 0; i < 37; ++i) CHECK(results[i] == -9000000001LL);
}

static void integer_rows(cfjit_scope token, void *p) {
    struct state *state = p;
    int64_t src[37] = {INT64_MIN, INT64_MAX, 0, 1, -1};
    int64_t dst[38] = {0};
    for (int i = 5; i < 37; ++i) src[i] = INT64_C(8589934599) * (i - 19);
    if (state) {
        /* Compare with actual guest execution. Scalar and batch scopes
         * may both use the same affine proof. */
        cfjit_bound_i64 key;
        CHECK(!cfjit_bind_i64(state->ctx, "wide_affine", 1, &key, NULL, 0));
        cfjit_i64_unary fn = cfjit_i64_unary_from_scope(token);
        for (int i = 0; i < 37; ++i) {
            int64_t guest, scalar;
            CHECK(!cfjit_call_bound_i64v(state->ctx, &key, &src[i], 1, &guest, NULL, 0));
            CHECK(!cfjit_i64_unary_call(fn, src[i], &scalar) && scalar == guest);
        }
    }
    for (int n = 1; n <= 37; ++n) {
        dst[n] = 99;
        CHECK(!cfjit_scope_batch_i64(token, src, 1, n, dst));
        CHECK(dst[n] == 99);
        for (int i = 0; i < n; ++i) {
            int64_t scalar;
            CHECK(!cfjit_scope_i64v(token, src + i, 1, &scalar));
            CHECK(dst[i] == scalar);
        }
    }
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc((size_t)n);
    CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n && !fclose(f));
    struct state s = {cfjit_owner_new(), 0, 0, n, data};
    char err[128];
    CHECK(s.ctx > 0);
    int64_t old = cfjit_load(s.ctx, data, n, err, sizeof err);
    CHECK(old > 0);
    s.module = old;
    cfjit_i64_binary expired;
    int64_t sentinel = 91;
    CHECK(!cfjit_with_scope(s.ctx, old, "two", cfjit_scope_i64(2), callable, &expired, err, sizeof err));
    CHECK(cfjit_i64_binary_call(expired, 5, 6, &sentinel) == -2 && sentinel == 91);
    CHECK(cfjit_direct_i64_2(expired.token, 5, 6, &sentinel) == -2 && sentinel == 91);
    const char *pairs[] = {"two", "difference", "reversed", "scaled_product",
                           "mask_pair", "union_pair", "xor_pair", "repeated"};
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; ++i) {
        struct binary_reference ref;
        ref.ctx = s.ctx;
        CHECK(!cfjit_bind_i64(s.ctx, pairs[i], 2, &ref.key, NULL, 0));
        CHECK(!cfjit_with_scope(s.ctx, old, pairs[i], cfjit_scope_i64(2), compare_pair, &ref, err, sizeof err));
    }
    const char *ints[] = {"zero", "square", "two", "three", "four", "five", "six", "seven", "eight"};
    const char *floats[] = {"fp0", "fp1", "fp2", "fp3", "fp4"};
    for (int i = 0; i <= 8; ++i)
        CHECK(!cfjit_with_scope(s.ctx, old, ints[i], cfjit_scope_i64(i), check_int_rows, &i, err, sizeof err));
    for (int i = 0; i <= 4; ++i)
        CHECK(!cfjit_with_scope(s.ctx, old, floats[i], cfjit_scope_f64(i), check_float_rows, &i, err, sizeof err));
    CHECK(cfjit_with_scope(s.ctx, old, "zero", cfjit_scope_i64(256), outer, &s, err, sizeof err) == -1);
    CHECK(cfjit_with_scope(s.ctx, old, "zero", cfjit_scope_f64(-256), outer, &s, err, sizeof err) == -1);
    CHECK(!cfjit_with_scope(s.ctx, old, "wide_affine", cfjit_scope_i64(1), integer_rows, &s, err, sizeof err));
    CHECK(!cfjit_with_scope(s.ctx, old, "transform", cfjit_scope_i64(1), integer_rows, NULL, err, sizeof err));
    CHECK(!cfjit_with_scope(s.ctx, old, "square", cfjit_scope_i64(1), integer_rows, NULL, err, sizeof err));
    CHECK(cfjit_with_scope(s.ctx, old, "zero", cfjit_scope_i64(0), NULL, &s, err, sizeof err) == -1);
    CHECK(!cfjit_with_scope(s.ctx, old, "zero", cfjit_scope_i64(0), outer, &s, err, sizeof err));
    CHECK(!cfjit_with_scope(s.ctx, old, "eight", cfjit_scope_i64(8), digits, NULL, err, sizeof err));
    rejected(s.outer);
    CHECK(!cfjit_with_scope(s.ctx, old, "bump", cfjit_scope_i64(1), replace, &s, err, sizeof err));
    CHECK(!cfjit_owner_drain(s.ctx) && !err[0]);
    CHECK(cfjit_with_scope(s.ctx, old, "zero", cfjit_scope_i64(0), outer, &s, err, sizeof err) == -2);
    int64_t x = 2, value = -1;
    CHECK(!cfjit_call_i64v(s.ctx, "bump", &x, 1, &value, err, sizeof err) && value == 2);
    CHECK(!cfjit_with_scope(s.ctx, s.module, "count_and_return", cfjit_scope_i64(0), effect_rows, NULL, err, sizeof err));
    x = 0;
    CHECK(!cfjit_call_i64v(s.ctx, "bump", &x, 1, &value, err, sizeof err) && value == 39);
    CHECK(!cfjit_with_scope(s.ctx, s.module, "counted_pair", cfjit_scope_i64(2), counted_pair, NULL, err, sizeof err));
    CHECK(!cfjit_call_i64v(s.ctx, "bump", &x, 1, &value, err, sizeof err) && value == 43);
    /* The floating call may reserve s exclusively. Nest through a separate
     * owner to test thread-local restoration independently of that policy. */
    struct state other = {cfjit_owner_new(), 0, 0, n, data};
    CHECK(other.ctx > 0);
    other.module = cfjit_load(other.ctx, data, n, err, sizeof err);
    CHECK(other.module > 0);
    CHECK(!cfjit_with_scope(s.ctx, 0, "fp4", cfjit_scope_f64(4), floating, &other, err, sizeof err));
    CHECK(!cfjit_close(other.ctx));
    CHECK(!cfjit_close(s.ctx));
    rejected(s.outer);
    free(data);
    puts("ok");
    return 0;
}
