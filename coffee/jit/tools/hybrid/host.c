/* AOT caller -> checked JIT entry -> registered AOT provider. */
#include "hybrid_imports.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int64_t aot_request(cfjit_ctx, int64_t, void *);

static int64_t load(cfjit_ctx ctx, const char *path, char *err, int64_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    int64_t mod = -1;
    long bytes = 0;
    if (!fseek(f, 0, SEEK_END)) bytes = ftell(f);
    if (bytes > 0 && !fseek(f, 0, SEEK_SET)) {
        size_t n = (size_t)bytes;
        void *data = malloc(n);
        if (data && fread(data, 1, n, f) == n)
            mod = cfjit_load(ctx, data, bytes, err, cap);
        free(data);
    }
    fclose(f);
    return mod;
}

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "hybrid:%d failed %s (%s)\n", __LINE__, #expr, err); \
    goto cleanup; \
} } while (0)

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    char err[256] = {0};
    int status = 1;
    int64_t out = -99, units = 5;
    double amount = 24.0, result = -99.0;
    cfjit_ctx ctx = cfjit_owner_new();
    CHECK(ctx > 0);
    CHECK(load(ctx, argv[1], err, sizeof err) == -4);
    CHECK(hybrid_register(ctx) == 0);
    /* The old plugin expects a one-argument price instead of two. */
    CHECK(load(ctx, argv[2], err, sizeof err) == -4);
    CHECK(strstr(err, "hybrid_i64_1_aot_price") != NULL);
    int64_t module = load(ctx, argv[1], err, sizeof err);
    CHECK(module > 0);
    CHECK(aot_request(ctx, units, &out) == 0 && out == 42);
    CHECK(cfjit_call_f64v(ctx, "discount", &amount, 1, &result, err, sizeof err) == 0);
    CHECK(result == 17.0);
    CHECK(cfjit_call_i64v(ctx, "discount", &units, 1, &out, err, sizeof err) == -2);
    CHECK(out == 42);
    CHECK(cfjit_unload(ctx, module) == 0);
    CHECK(aot_request(ctx, units, &out) == -2 && out == 42);
    status = 0;
cleanup:
    if (ctx > 0 && cfjit_close(ctx) != 0) return 1;
    if (!status) puts("hybrid AOT/JIT ok");
    return status;
}
