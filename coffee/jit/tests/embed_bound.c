/* Compile tests/fixtures/bound_fixture.cf as a runtime library for the target.
 * Link this host against libcfjit or cfjit.lib and pass the image path. */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "embed_bound.c:%d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

/* Exercise scalar reservations through both entry points. Arguments stay
 * borrowed until dispatch finishes, including when output aliases one. */
static void check_scalar(cfjit_ctx ctx) {
    char err[128];
    cfjit_bound_i64 key;
    int64_t args[] = {1, 2, 3, 4, 5, 6, 7, 8};
    int64_t out = 0;
    CHECK(!cfjit_bind_i64(ctx, "zero", 0, &key, err, sizeof err));
    CHECK(!cfjit_call_bound_i64v(ctx, &key, NULL, 0, &out, err, sizeof err));
    CHECK(out == -INT64_C(9000000001) && !err[0]);
    CHECK(!cfjit_bind_i64(ctx, "two", 2, &key, err, sizeof err));
    int64_t pair[2] = {7, -8};
    for (int i = 0; i < 96; ++i) {
        err[0] = '!';
        CHECK(!cfjit_call_bound_i64v(ctx, &key, pair, 2, pair, err, sizeof err));
        CHECK(pair[0] == 7 - 8 * (i + 1) && !err[0]);
    }
    CHECK(!cfjit_bind_i64(ctx, "eight", 8, &key, err, sizeof err));
    CHECK(cfjit_call_bound_i64v(ctx, &key, args, 7, &args[7], err, sizeof err) == -2);
    CHECK(args[7] == 8 && err[0]);
    CHECK(!cfjit_call_bound_i64v(ctx, &key, args, 8, &args[7], err, sizeof err));
    CHECK(args[7] == 12345678 && !err[0]);
    args[7] = 8;
    CHECK(!cfjit_call_i64v(ctx, "eight", args, 8, args, err, sizeof err));
    CHECK(args[0] == 12345678 && !err[0]);

    /* Exclusive scalar calls must release the reservation on return. */
    CHECK(!cfjit_bind_i64(ctx, "bump", 1, &key, err, sizeof err));
    CHECK(!cfjit_call_bound_i64v(ctx, &key, args + 1, 1, &out, err, sizeof err));
    CHECK(out == 2);
    CHECK(!cfjit_call_i64v(ctx, "bump", args + 2, 1, &out, err, sizeof err));
    CHECK(out == 5);
    CHECK(!cfjit_call_void(ctx, "clear", NULL, 0, err, sizeof err));
    CHECK(!cfjit_call_bound_i64v(ctx, &key, args + 3, 1, &out, err, sizeof err));
    CHECK(out == 4 && !err[0]);
    CHECK(!cfjit_call_void(ctx, "clear", NULL, 0, err, sizeof err));
}

/* Compare proven expressions and ordinary guest dispatch, including
 * wrapping arithmetic and both permitted input/output aliases. */
static void check_plans(cfjit_ctx ctx) {
    char err[128];
    cfjit_bound_i64 key;
    const char *names[] = {"two", "difference", "reversed", "scaled_product",
                           "mask_pair", "union_pair", "xor_pair", "repeated",
                           "offset_pair", "offset_mask", "offset_sub", "reverse_offset",
                           "shared_offset", "offset_tail"};
    const int64_t values[] = {INT64_MIN, INT64_MAX, -1, 0, 1, -8589934597LL};
    const size_t count = sizeof values / sizeof *values;
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i) {
        CHECK(!cfjit_bind_i64(ctx, names[i], 2, &key, err, sizeof err));
        for (size_t j = 0; j < count; ++j) {
            for (int alias = 0; alias < 2; ++alias) {
                int64_t pair[] = {values[j], values[count - 1 - j]}, expected;
                CHECK(!cfjit_call_i64v(ctx, names[i], pair, 2, &expected, err, sizeof err));
                err[0] = '!';
                CHECK(!cfjit_call_bound_i64v(ctx, &key, pair, 2, pair + alias, err, sizeof err));
                CHECK(pair[alias] == expected && !err[0]);
            }
        }
    }
    /* The same return shapes with side effects must execute guest code. */
    int64_t pair[] = {3, 4}, value;
    CHECK(!cfjit_bind_i64(ctx, "count_and_return", 0, &key, err, sizeof err));
    CHECK(!cfjit_call_bound_i64v(ctx, &key, NULL, 0, &value, err, sizeof err));
    CHECK(value == -INT64_C(9000000001));
    CHECK(!cfjit_bind_i64(ctx, "counted_pair", 2, &key, err, sizeof err));
    CHECK(!cfjit_call_bound_i64v(ctx, &key, pair, 2, &value, err, sizeof err));
    CHECK(value == 12);
    CHECK(!cfjit_call_i64v(ctx, "bump", pair, 1, &value, err, sizeof err));
    CHECK(value == 5);
    CHECK(!cfjit_call_void(ctx, "clear", NULL, 0, err, sizeof err));
}

static void check_f64(cfjit_ctx ctx) {
    char err[128];
    const char *names[] = {"fp0", "fp1", "fp2", "fp3", "fp4"};
    const double args[] = {1.25, -0.5, 4.0, 0.125, 0.0};
    const double values[] = {-0.375, 1.25, 1.75, -0.75, 7.125};
    CHECK(cfjit_caps() & CFJIT_CAP_THREADED);
    for (int i = 0; i <= 4; i++) {
        double result = 123.0;
        err[0] = '!';
        CHECK(!cfjit_call_f64v(ctx, names[i], i ? args : NULL, i, &result, err, sizeof err));
        CHECK(!err[0] && result == values[i]);
    }
    double result = 123.0;
    const char *wrong[] = {"zero", "fp_mixed", "fp_narrow", "fp_narrow_return",
                           "fp_too_many", "fp1", "missing"};
    const int arity[] = {0, 2, 1, 1, 4, 0, 1};
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        CHECK(cfjit_call_f64v(ctx, wrong[i], args, arity[i], &result, err, sizeof err) == -2);
        CHECK(err[0] && result == 123.0);
    }
    CHECK(cfjit_call_f64v(ctx, "fp1", args, 1, NULL, err, sizeof err) == -1);
    CHECK(cfjit_call_f64v(ctx, "fp1", NULL, 1, &result, err, sizeof err) == -1);
    CHECK(cfjit_call_f64v(ctx, "fp_too_many", args, 5, &result, err, sizeof err) == -1);
    CHECK(result == 123.0);
    int64_t x = 19;
    CHECK(cfjit_call_i64v(ctx, "fp1", &x, 1, &x, err, sizeof err) == -2 && x == 19);
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long n = ftell(f);
    CHECK(n > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc((size_t)n);
    CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n && !fclose(f));
    char err[128];
    cfjit_ctx ctx = cfjit_owner_new(), peer = cfjit_new();
    CHECK(ctx > 0 && peer > 0);
    int64_t mod = cfjit_load(ctx, data, n, err, sizeof err);
    CHECK(mod > 0 && cfjit_load(peer, data, n, err, sizeof err) > 0);
    int64_t progress[] = {-1, -2, -3, -4, -5};
    CHECK(cfjit_owner_progress(peer, mod, progress) == -1);
    CHECK(cfjit_owner_progress(ctx, 0, progress) == -1);
    CHECK(cfjit_owner_progress(ctx, mod, NULL) == -1);
    for (int i = 0; i < 5; ++i) CHECK(progress[i] == -1 - i);
    CHECK(!cfjit_owner_progress(ctx, mod, progress));
    CHECK(progress[0] >= progress[1] && progress[1] >= 0 && progress[2] >= 0);
    CHECK(!progress[3] && progress[4] == -5);
    check_f64(ctx);
    check_f64(peer);
    check_scalar(ctx);
    check_scalar(peer);
    check_plans(ctx);
    check_plans(peer);
    cfjit_bound_i64 key, saved;
    memset(&key, 0x5a, sizeof key);
    saved = key;
    CHECK(cfjit_bind_i64(ctx, "clear", 0, &key, err, sizeof err) == -2);
    CHECK(err[0] && !memcmp(&saved, &key, sizeof key));
    CHECK(cfjit_bind_i64(ctx, "transform", 1, NULL, err, sizeof err) == -1);
    char name[] = "transform";
    CHECK(!cfjit_bind_i64(ctx, name, 1, &key, err, sizeof err) && !err[0]);
    memset(name, 0, sizeof name);
    saved = key;
    int64_t x = 2, value = 73;
    CHECK(cfjit_call_bound_i64v(peer, &key, &x, 1, &value, err, sizeof err) == -2);
    CHECK(cfjit_call_bound_i64v(ctx, NULL, &x, 1, &value, err, sizeof err) == -1);
    CHECK(cfjit_call_bound_i64v(ctx, &key, NULL, 1, &value, err, sizeof err) == -1);
    CHECK(cfjit_call_bound_i64v(ctx, &key, NULL, 0, &value, err, sizeof err) == -2);
    CHECK(value == 73 && err[0]);
    CHECK(!cfjit_call_bound_i64v(ctx, &saved, &x, 1, &value, err, sizeof err));
    CHECK(value == 44 && !err[0]);
    CHECK(cfjit_owner_replace(ctx, mod, "bad", 3, err, sizeof err) < 0);
    for (int workers = 1; workers <= 2; ++workers) {
        int64_t shifted[] = {0, 1, 2, 3};
        CHECK(!cfjit_map_bound_i64(ctx, &key, shifted, 3, shifted + 1, workers, err, sizeof err));
        CHECK(shifted[0] == 0 && shifted[1] == 28 && shifted[2] == 36 && shifted[3] == 44);
    }
    /* Ordinary replacement keeps the old mapping alive, but its binding
     * must cease to work at publication, even before explicit unload. */
    int64_t next = cfjit_replace(ctx, mod, data, n, err, sizeof err);
    CHECK(next > 0 && next != mod);
    CHECK(!cfjit_owner_progress(ctx, next, progress));
    for (int i = 0; i < 4; ++i) CHECK(progress[i] == 0);
    CHECK(progress[4] == -5);
    value = -501;
    CHECK(cfjit_call_bound_i64v(ctx, &key, &x, 1, &value, err, sizeof err) == -2);
    CHECK(cfjit_map_bound_i64(ctx, &key, &x, 1, &value, 1, err, sizeof err) == -2);
    CHECK(value == -501 && err[0]);
    CHECK(!cfjit_unload(ctx, mod));
    CHECK(cfjit_owner_progress(ctx, mod, progress) == -1);
    for (int i = 0; i < 4; ++i) CHECK(progress[i] == 0);
    CHECK(!cfjit_bind_i64(ctx, "transform", 1, &key, err, sizeof err));
    /* Only the replacement survives, possibly above an empty slot zero. */
    CHECK(cfjit_call_bound_i64v(ctx, &saved, &x, 1, &value, err, sizeof err) == -2);
    CHECK(value == -501 && err[0]);
    CHECK(!cfjit_call_bound_i64v(ctx, &key, &x, 1, &value, err, sizeof err));
    CHECK(value == 44 && !err[0]);
    CHECK(cfjit_swap(ctx, next, data, n, err, sizeof err) > 0);
    check_f64(ctx);
    CHECK(cfjit_call_bound_i64v(ctx, &key, &x, 1, &value, err, sizeof err) == -2);
    free(data);
    CHECK(!cfjit_close(peer) && !cfjit_close(ctx));
    CHECK(cfjit_call_bound_i64v(ctx, &saved, &x, 1, &value, err, sizeof err) == -1);
    puts("ok");
    return 0;
}
