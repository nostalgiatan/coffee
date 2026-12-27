/* Compile tests/bound_fixture.cf as a runtime library for the target.
 * Link this host against libcfjit or cfjit.lib and pass the image path. */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "embed_bound.c:%d: %s\n", __LINE__, #c); exit(1); \
} } while (0)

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
    value = -501;
    CHECK(cfjit_call_bound_i64v(ctx, &key, &x, 1, &value, err, sizeof err) == -2);
    CHECK(cfjit_map_bound_i64(ctx, &key, &x, 1, &value, 1, err, sizeof err) == -2);
    CHECK(value == -501 && err[0]);
    CHECK(!cfjit_unload(ctx, mod));
    CHECK(!cfjit_bind_i64(ctx, "transform", 1, &key, err, sizeof err));
    CHECK(cfjit_swap(ctx, next, data, n, err, sizeof err) > 0);
    CHECK(cfjit_call_bound_i64v(ctx, &key, &x, 1, &value, err, sizeof err) == -2);
    free(data);
    CHECK(!cfjit_close(peer) && !cfjit_close(ctx));
    CHECK(cfjit_call_bound_i64v(ctx, &saved, &x, 1, &value, err, sizeof err) == -1);
    puts("ok");
    return 0;
}
