/* Trusted macOS module, ordinary executable. No sandbox. */
#include "probe_clock.h"
#include "worker.h"
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "lifecycle:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int64_t now(void) {
    struct timespec t;
    CHECK(probe_clock(CLOCK_MONOTONIC, &t) == 0);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int snapshot(const char *stage) {
    DIR *dir = opendir("/dev/fd");
    CHECK(dir);
    int descriptors = 0;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] != '.') ++descriptors;
    }
    CHECK(closedir(dir) == 0);
    --descriptors; /* exclude the directory we just closed */
    malloc_statistics_t heap = {0};
    malloc_zone_statistics(NULL, &heap);
    mach_task_basic_info_data_t mem;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    CHECK(task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&mem, &count) == KERN_SUCCESS);
    struct rusage usage;
    CHECK(getrusage(RUSAGE_SELF, &usage) == 0);
    printf("resources %s %d %zu %llu %ld %lld %lld\n", stage, descriptors,
           (size_t)heap.size_in_use, (unsigned long long)mem.resident_size, (long)usage.ru_maxrss,
           (long long)usage.ru_utime.tv_sec * 1000000 + usage.ru_utime.tv_usec,
           (long long)usage.ru_stime.tv_sec * 1000000 + usage.ru_stime.tv_usec);
    return descriptors;
}

int main(int argc, char **argv) {
    enum { WARMUP = 16, CYCLES = 128, CALLS = 4096 };
    CHECK(argc == 2);
    FILE *f = fopen(argv[1], "rb");
    CHECK(f && fseek(f, 0, SEEK_END) == 0);
    long n = ftell(f);
    CHECK(n > 0 && fseek(f, 0, SEEK_SET) == 0);
    void *data = malloc((size_t)n);
    CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n && fclose(f) == 0);
    char err[512] = {0};
    int fds = 0;
    for (int i = -WARMUP; i < CYCLES; ++i) {
        if (i == 0) fds = snapshot("start");
        int64_t x = i, out = 0;
        int64_t start = now();
        cfjit_ctx ctx = cfjit_owner_new();
        CHECK(ctx > 0 && cfjit_worker_setup(ctx) == 0);
        int64_t setup = now();
        CHECK(cfjit_load(ctx, data, n, err, sizeof err) > 0);
        int64_t loaded = now();
        CHECK(cfjit_call_i64v(ctx, "compute", &x, 1, &out, err, sizeof err) == 0);
        int64_t first = now();
        CHECK(out == 3 * x + 1);
        int64_t begin = now();
        for (x = 0; x < CALLS; ++x) {
            CHECK(cfjit_call_i64v(ctx, "compute", &x, 1, &out, err, sizeof err) == 0);
            CHECK(out == 3 * x + 1);
        }
        int64_t hot = now();
        CHECK(cfjit_close(ctx) == 0);
        int64_t end = now();
        if (i < 0) continue;
        printf("callback_setup %" PRId64 "\ncallback_load %" PRId64 "\n"
               "callback_first %" PRId64 "\ncallback_hot %.6f\ncallback_close %" PRId64 "\n",
               setup - start, loaded - setup, first - loaded, (double)(hot - begin) / CALLS, end - hot);
    }
    CHECK(snapshot("end") == fds);
    /* Keep the high-churn phase separate from the timed hot calls. */
    for (int i = 0; i < 1024; ++i) {
        int64_t x = i, out = 0;
        cfjit_ctx owner = cfjit_owner_new();
        CHECK(owner > 0 && cfjit_worker_setup(owner) == 0);
        CHECK(cfjit_load(owner, data, n, err, sizeof err) > 0);
        CHECK(cfjit_call_i64v(owner, "compute", &x, 1, &out, err, sizeof err) == 0);
        CHECK(out == 3 * x + 1);
        CHECK(cfjit_close(owner) == 0);
        if (i == 511) CHECK(snapshot("middle") == fds);
    }
    CHECK(snapshot("late") == fds);
    CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    free(data);
    return fflush(stdout) || ferror(stdout);
}
