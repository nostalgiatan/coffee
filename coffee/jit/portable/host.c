/* Single-threaded embedding probe. Use the target .cflib pair from build.sh. */
#include "worker.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#ifndef _WIN32
#include <errno.h>
#include <sys/wait.h>
#endif

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

struct artifact {
    void *data;
    int64_t size;
};

static struct artifact read_cflib(const char *path) {
    FILE *f = fopen(path, "rb");
    CHECK(f && fseek(f, 0, SEEK_END) == 0);
    long n = ftell(f);
    CHECK(n > 3 && fseek(f, 0, SEEK_SET) == 0);
    struct artifact image = {malloc((size_t)n), n};
    CHECK(image.data && fread(image.data, 1, (size_t)n, f) == (size_t)n);
    CHECK(fclose(f) == 0);
    return image;
}

static int64_t host_scale(int64_t x) {
    return 3 * x;
}

typedef int64_t (*unary)(int64_t);
_Static_assert(sizeof(unary) == sizeof(void *), "function pointer size");

int64_t cfjit_worker_setup(cfjit_ctx ctx) {
    unary scale = host_scale;
    void *callback;
    memcpy(&callback, &scale, sizeof callback);
    return cfjit_register(ctx, "host_scale", callback);
}

static void check_workers(struct artifact first, const int64_t *args, int64_t weighted) {
    const int64_t zero = 0;
    int64_t out = INT64_MIN;
    CHECK(cfjit_portable_run(first.data, first.size, "eight", args, 8, &out, 10000) == 0);
    CHECK(out == weighted);
    CHECK(cfjit_portable_run(first.data, first.size, "clear", NULL, 0, NULL, 10000) == 0);
    CHECK(cfjit_portable_run(first.data, first.size, "eight", args, 7, &out, 10000) == -2);
    CHECK(cfjit_portable_run(first.data, 3, "state", NULL, 0, &out, 10000) == -3);
    CHECK(cfjit_portable_run(first.data, first.size, "fault", &zero, 1, &out, 10000) == -5);
    CHECK(out == weighted);
    CHECK(cfjit_portable_run(first.data, first.size, "spin", NULL, 0, &out, 1000) == -7);
    CHECK(out == weighted);
    CHECK(cfjit_portable_run(first.data, first.size, "compute", args, 1, &out, 10000) == 0);
    CHECK(out == 3 * args[0] + 1);
#ifndef _WIN32
    CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
#endif
    puts("PASS trusted subprocess worker (no sandbox): call, crash, timeout, recovery");
}

static int64_t call(cfjit_ctx ctx, const char *name, const int64_t *args,
                    int64_t argc, int64_t expected) {
    char err[200] = "!";
    int64_t result = INT64_MIN;
    int64_t status = cfjit_call_i64v(ctx, name, args, argc, &result, err, sizeof err);
    if (status != expected)
        fprintf(stderr, "%s returned %" PRId64 ": %.200s\n", name, status, err);
    CHECK(status == expected);
    if (status == 0) CHECK(!err[0]);
    else CHECK(result == INT64_MIN && err[0] && memchr(err, 0, sizeof err));
    return result;
}

static void check_code_page(void *entry, int live) {
#ifdef __APPLE__
    mach_vm_address_t addr = (mach_vm_address_t)(uintptr_t)entry;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    kern_return_t rc = mach_vm_region(mach_task_self(), &addr, &size,
                                      VM_REGION_BASIC_INFO_64,
                                      (vm_region_info_t)&info, &count, &object);
    if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
    /* A hole returns the next region, or KERN_INVALID_ADDRESS at the end. */
    if (!live) {
        CHECK(rc == KERN_INVALID_ADDRESS ||
              (rc == KERN_SUCCESS && addr > (mach_vm_address_t)(uintptr_t)entry));
        return;
    }
    CHECK(rc == KERN_SUCCESS && addr <= (mach_vm_address_t)(uintptr_t)entry);
    CHECK(info.protection == (VM_PROT_READ | VM_PROT_EXECUTE));
#elif defined(_WIN32)
    MEMORY_BASIC_INFORMATION page;
    CHECK(VirtualQuery(entry, &page, sizeof page) != 0);
    if (live) CHECK(page.State == MEM_COMMIT && page.Protect == PAGE_EXECUTE_READ);
    else CHECK(page.State == MEM_FREE);
#else
    (void)entry;
    (void)live;
#endif
}

int main(int argc, char **argv) {
#ifdef _WIN32
    if (argc == 4 && strcmp(argv[1], "--worker-child") == 0)
        return (int)cfjit_worker_child(strtoll(argv[2], NULL, 10), strtoll(argv[3], NULL, 10));
#endif
    if (argc != 3) {
        fprintf(stderr, "usage: host first.cflib second.cflib\n");
        return 2;
    }
    struct artifact first = read_cflib(argv[1]), second = read_cflib(argv[2]);
    cfjit_ctx ctx = cfjit_new();
    CHECK(ctx > 0);
    char err[200] = {0};
    int64_t missing = cfjit_load(ctx, first.data, first.size, err, sizeof err);
    if (missing != -4) fprintf(stderr, "initial load: %" PRId64 " %.200s\n", missing, err);
    CHECK(missing == -4 && memchr(err, 0, sizeof err) && strstr(err, "host_scale"));

    CHECK(cfjit_worker_setup(ctx) == 0);
    int64_t old = cfjit_load(ctx, first.data, first.size, err, sizeof err);
    if (old <= 0) fprintf(stderr, "load: %.200s\n", err);
    CHECK(old > 0);
    void *address = cfjit_unsafe_sym(ctx, "compute");
    CHECK(address);
    check_code_page(address, 1);
    unary original;
    memcpy(&original, &address, sizeof original);

    int64_t x = -INT64_C(5000000000);
    const int64_t wide = INT64_C(4294967296);
    const int64_t args[] = {wide + 1, 2, 3, 4, 5, 6, 7, 8 - wide};
    const int64_t weighted = 204 - 7 * wide;
    CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 1);
    CHECK(call(ctx, "eight", args, 8, 0) == weighted);
    call(ctx, "eight", args, 7, -2);
    call(ctx, "compute", NULL, 1, -1);
    CHECK(call(ctx, "state", NULL, 0, 0) == 0);
    CHECK(cfjit_call_void(ctx, "store_eight", args, 8, err, sizeof err) == 0);
    CHECK(!err[0] && call(ctx, "state", NULL, 0, 0) == weighted);

    check_workers(first, args, weighted);
    CHECK(call(ctx, "state", NULL, 0, 0) == weighted);

    CHECK(cfjit_replace(ctx, old, second.data, 3, err, sizeof err) == -1);
    CHECK(err[0] && call(ctx, "compute", &x, 1, 0) == 3 * x + 1);
    int64_t fresh = cfjit_replace(ctx, old, second.data, second.size, err, sizeof err);
    if (fresh <= 0) fprintf(stderr, "replace: %.200s\n", err);
    CHECK(fresh > 0 && fresh != old);
    CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 100);
    call(ctx, "state", NULL, 0, -2);
    CHECK(original(x) == 3 * x + 1);
    CHECK(cfjit_unload(ctx, old) == 0);
    check_code_page(address, 0);
    CHECK(cfjit_unload(ctx, old) == -1);
    CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 100);
    CHECK(cfjit_unload(ctx, fresh) == 0);
    call(ctx, "compute", &x, 1, -2);
    CHECK(cfjit_close(ctx) == 0 && cfjit_close(ctx) == -1);
    free(first.data);
    free(second.data);
    puts("ok");
    return 0;
}
