/* Load one trusted plugin and call price(quantity, cents). */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    unsigned char *data = size > 0 && size <= INT32_MAX ? malloc((size_t)size) : NULL;
    int ok = data && fseek(f, 0, SEEK_SET) == 0 && fread(data, 1, size, f) == (size_t)size;
    if (fclose(f) || !ok) {
        free(data);
        return 2;
    }
    cfjit_ctx ctx = cfjit_owner_new();
    char error[512] = {0};
    int64_t module = ctx > 0 ? cfjit_load(ctx, data, size, error, sizeof error) : 0;
    free(data);
    cfjit_bound_i64 price;
    int64_t args[] = {6, 7}, result = 0;
    ok = module > 0 &&
         cfjit_bind_i64(ctx, "price", 2, &price, error, sizeof error) == 0 &&
         cfjit_call_bound_i64v(ctx, &price, args, 2, &result, error, sizeof error) == 0;
    if (ctx > 0 && cfjit_close(ctx) != 0) ok = 0;
    if (!ok) {
        fprintf(stderr, "cfjit: %s\n", error);
        return 1;
    }
    printf("%" PRId64 "\n", result);
    return 0;
}
