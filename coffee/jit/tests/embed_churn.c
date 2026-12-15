/* Linux C ABI stress host for tools/bench-embed.sh. Each mode gets a fresh
 * process. Sample at fixed live module counts, outside the timed loop. */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef long (*unary)(long);

static char *read_module(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f || fseek(f, 0, SEEK_END) || (*size = ftell(f)) <= 0) exit(90);
    rewind(f);
    char *data = malloc(*size);
    if (!data || fread(data, 1, *size, f) != (size_t)*size || fclose(f)) exit(91);
    return data;
}

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) exit(92);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void sample(const char *mode, long count, double us) {
    char line[1024];
    long maps = 0, rss = -1, vm = -1;
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f) exit(93);
    while (fgets(line, sizeof line, f)) maps += strchr(line, '\n') != NULL;
    fclose(f);
    f = fopen("/proc/self/status", "r");
    if (!f) exit(94);
    while (fgets(line, sizeof line, f)) sscanf(line, "VmSize: %ld", &vm);
    fclose(f);
    f = fopen("/proc/self/smaps_rollup", "r");
    if (!f) exit(95);
    while (fgets(line, sizeof line, f)) sscanf(line, "Rss: %ld", &rss);
    fclose(f);
    if (!maps || vm < 0 || rss < 0) exit(96);
    printf("%s %ld %.3f %ld %ld %ld\n", mode, count, us, maps, vm, rss);
    fflush(stdout);
}

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s cycle %ld failed: %s (%s)\n", mode, i, #x, err); return 1; \
} } while (0)
#define LOAD(k) cfjit_load(c, data[k], n[k], err, sizeof err)

/* A separate process, linked against the shared library. The clock starts
 * after dynamic loading and file I/O. Include lookup and pinning in every call. */
static int latency(const char *mode) {
    char err[256] = {0};
    long n[3], i = 0;
    int chain = strcmp(mode, "hot") != 0;
    const char *entry = chain ? "outer" : "compute";
    const char *files[] = {"v1.cflib", "caller.cflib", "outer.cflib"};
    int count = chain ? 3 : 1;
    char *data[3];
    for (int j = 0; j < count; ++j) data[j] = read_module(files[j], &n[j]);
    int64_t x = 3, result = 0;
    double start = now();
    cfjit_ctx c = chain ? cfjit_owner_new() : cfjit_new();
    double created = now();
    CHECK(c > 0);
    for (int j = 0; j < count; ++j) {
        CHECK(LOAD(j) > 0);
        /* Shadowed copies leave compute bound to the first provider.
         * Put the root in slot 2 or 255 with the same three reachable images. */
        if ((j == 2 && !strcmp(mode, "sparse")) || (j == 1 && !strcmp(mode, "late"))) {
            for (int k = 0; k < 253; ++k) CHECK(LOAD(0) > 0);
        }
    }
    double loaded = now();
    CHECK(!cfjit_call_i64v(c, entry, &x, 1, &result, err, sizeof err));
    CHECK(result == (chain ? 11 : 4));
    double called = now();
    printf("first_us new=%.3f load=%.3f call=%.3f\n",
           (created - start) * 1e6, (loaded - created) * 1e6, (called - loaded) * 1e6);
    sample(mode, 0, 0);
    for (int batch = 0; batch < 10; ++batch) {
        start = now();
        for (int j = 0; j < 100000; ++j) {
            ++i;
            x = i;
            CHECK(!cfjit_call_i64v(c, entry, &x, 1, &result, err, sizeof err));
            CHECK(result == (chain ? 2 * (i + 1) + 3 : i + 1));
        }
        sample(mode, i, (now() - start) * 10);
    }
    CHECK(!cfjit_close(c));
    for (int j = 0; j < count; ++j) free(data[j]);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && (!strcmp(argv[1], "hot") || !strcmp(argv[1], "chain") ||
                      !strcmp(argv[1], "sparse") || !strcmp(argv[1], "late")))
        return latency(argv[1]);
    if (argc != 3) return 2;
    const char *mode = argv[1];
    long size = atol(argv[2]), i = 0;
    int close_each = !strcmp(mode, "close"), fail = !strcmp(mode, "rollback");
    int swap = fail || !strcmp(mode, "replace");
    char err[256] = {0};
    CHECK(size > 0 && size <= 1000000 && (close_each || swap || !strcmp(mode, "unload")));
    const char *files[] = {"v1.cflib", "v2.cflib", "caller.cflib", "other.cflib"};
    long n[4], a = 0, b = 0;
    char *data[4];
    for (int j = 0; j < 4; j++) data[j] = read_module(files[j], &n[j]);
    cfjit_ctx c = 0;
    unary run = NULL;
    if (!close_each) {
        c = cfjit_new();
        CHECK(c);
    }
    if (swap) {
        a = LOAD(0);
        b = LOAD(2);
        CHECK(a > 0 && b > 0);
        run = (unary)cfjit_unsafe_sym(c, "run");
        CHECK(run && run(3) == 8);
    }
    sample(mode, 0, 0);
    for (int block = 0; block < 10; block++) {
        double start = now();
        for (long j = 0; j < size; j++) {
            i++;
            if (swap) {
                int k = fail ? 3 : (i & 1);
                long r = cfjit_replace(c, a, data[k], n[k], err, sizeof err);
                if (fail) {
                    CHECK(r == -5 && strstr(err, "compute"));
                    CHECK(!cfjit_unsafe_sym(c, "other"));
                } else {
                    CHECK(r > 0 && cfjit_unload(c, a) == 0);
                    a = r;
                }
                long want = fail ? 4 : 4 + k;
                CHECK(run(3) == 2 * want);
                unary compute = (unary)cfjit_unsafe_sym(c, "compute");
                CHECK(compute && compute(3) == want);
            } else {
                if (close_each) c = cfjit_new();
                CHECK(c && !cfjit_unsafe_sym(c, "compute"));
                a = LOAD(0);
                CHECK(a > 0);
                unary compute = (unary)cfjit_unsafe_sym(c, "compute");
                CHECK(compute && compute(3) == 4);
                if (close_each) cfjit_free(c);
                else CHECK(cfjit_unload(c, a) == 0 && !cfjit_unsafe_sym(c, "compute"));
            }
        }
        sample(mode, i, (now() - start) * 1e6 / size);
    }
    if (swap) CHECK(cfjit_unload(c, b) == 0 && cfjit_unload(c, a) == 0);
    if (!close_each) cfjit_free(c);
    for (int j = 0; j < 4; j++) free(data[j]);
    return 0;
}
