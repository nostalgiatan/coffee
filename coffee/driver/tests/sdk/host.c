#include "cfjit.h"
#ifdef __APPLE__
#include "cfjit_worker.h"
#include <errno.h>
#include <sys/wait.h>
#endif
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
    int64_t args[] = {3, 250}, out = 0;
#ifdef __APPLE__
    /* Use a single-threaded host before creating any in-process context. */
    if (cfjit_portable_run(image, n, "spin", NULL, 0, &out, 100) != -7 || out != 0)
        return 1;
    if (cfjit_portable_run(image, n, "price", args, 2, &out, 5000) || out != 750)
        return 1;
    if (waitpid(-1, NULL, WNOHANG) != -1 || errno != ECHILD) return 1;
    out = 0;
#endif
    cfjit_ctx ctx = cfjit_new();
    if (ctx <= 0) return 1;
    int64_t mod = cfjit_load(ctx, image, n, err, sizeof err);
    int failed = mod <= 0 || cfjit_call_i64v(ctx, "price", args, 2, &out, err, sizeof err)
        || out != 750;
    if (failed) fprintf(stderr, "price failed: %s\n", err);
    if (cfjit_close(ctx)) failed = 1;
    free(image);
    return failed;
}
