#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *fp = fopen(argv[1], "rb");
    if (!fp || fseek(fp, 0, SEEK_END)) return 2;
    long n = ftell(fp);
    if (n < 1 || n > 1048576 || fseek(fp, 0, SEEK_SET)) return 2;
    char *image = malloc((size_t)n);
    if (!image || fread(image, 1, n, fp) != (size_t)n || fclose(fp)) return 2;
    char err[512] = {0};
    cfjit_ctx ctx = cfjit_new();
    if (ctx <= 0) return 1;
    int64_t mod = cfjit_load(ctx, image, n, err, sizeof err);
    int64_t args[] = {3, 250}, out = 0;
    int failed = mod <= 0 || cfjit_call_i64v(ctx, "price", args, 2, &out, err, sizeof err)
        || out != 750;
    if (failed) fprintf(stderr, "price failed: %s\n", err);
    if (cfjit_close(ctx)) failed = 1;
    free(image);
    return failed;
}
