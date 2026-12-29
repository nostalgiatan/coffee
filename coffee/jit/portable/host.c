/* Trusted embedding probe. Use the target .cflib pair from build.sh. */
#include "worker.h"
#ifdef CFJIT_THREADED
#include "cfjit.h"
#endif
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

#if defined(CFJIT_THREADED) && !defined(CFJIT_LEGACY_PROCESS_ABI)
/* The portable worker has a separate entry. The common process API must
 * reject even invalid arguments before inspecting inputs or writing out. */
static void check_process_abi(void) {
    static const char message[] = "process API unavailable on this target";
    /* The large negative length becomes +1 if a stack argument is narrowed. */
    static const int64_t sizes[] = {1, -INT64_C(4294967295), -1, 0, 1, 5,
                                   sizeof message - 1, sizeof message, sizeof message + 5};
    char storage[sizeof message + 7], expected[sizeof storage];
    int64_t out = INT64_C(0x123456789abcdef);
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; ++k) {
        int64_t n = sizes[k];
        char *err = k == 0 ? NULL : storage + 1;
        memset(expected, '!', sizeof expected);
        if (err && n > 0) {
            size_t bytes = (size_t)n < sizeof message ? (size_t)n : sizeof message;
            memcpy(expected + 1, message, bytes - 1);
            expected[bytes] = 0;
        }
        /* Reset both guards and the entire destination before each call. */
#define UNAVAILABLE(expr) do { \
    memset(storage, '!', sizeof storage); \
    CHECK((expr) == -8 && out == INT64_C(0x123456789abcdef)); \
    CHECK(!memcmp(storage, expected, sizeof storage)); \
} while (0)
        UNAVAILABLE(cfjit_call_i64_isolated(0, NULL, 0, &out, err, n));
        UNAVAILABLE(cfjit_run_i64_isolated(0, NULL, 0, NULL, 0, &out, err, n));
        UNAVAILABLE(cfjit_call_i64v_isolated(0, NULL, NULL, 0, &out, err, n));
        UNAVAILABLE(cfjit_call_void_isolated(0, NULL, NULL, 0, err, n));
        UNAVAILABLE(cfjit_run_void_isolated(0, NULL, 0, NULL, NULL, 0, err, n));
        UNAVAILABLE(cfjit_submit_i64v(0, NULL, NULL, 0, err, n));
        UNAVAILABLE(cfjit_submit_void(0, NULL, NULL, 0, err, n));
        UNAVAILABLE(cfjit_wait(0, 0, &out, 0, err, n));
#ifndef CFJIT_LEGACY_NARROW_PROCESS_ABI
        /* These four pass at least one diagnostic argument on the ARM64 stack. */
        UNAVAILABLE(cfjit_run_i64v_isolated(0, NULL, 0, NULL, NULL, 0, &out, err, n));
        UNAVAILABLE(cfjit_run(NULL, NULL, 0, NULL, NULL, 0, &out, 2, 17, 64, err, n));
        UNAVAILABLE(cfjit_run_i64v_worker(NULL, NULL, 0, NULL, NULL, 0, &out, 17, err, n));
        UNAVAILABLE(cfjit_run_void_worker(NULL, NULL, 0, NULL, NULL, 0, 17, err, n));
#endif
#undef UNAVAILABLE
    }
    CHECK(cfjit_cancel(0, 0) == -8);
    CHECK(cfjit_cancel_all(0) == -8);
#ifdef CFJIT_LEGACY_NARROW_PROCESS_ABI
    puts("PASS legacy portable process ABI: 10 unsupported entries");
#else
    puts("PASS portable process ABI: 14 unsupported entries, bounded errors and unchanged results");
#endif
}
#endif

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

#ifdef CFJIT_THREADED
#include "test_threads.h"

static int64_t blocking_scale(int64_t x) {
    if (x == -7) park_callback();
    return host_scale(x);
}

struct invocation {
    cfjit_ctx ctx;
    const char *entry;
};

static THREAD_ENTRY invoke(void *arg) {
    const struct invocation *op = arg;
    const int64_t x = -7;
    CHECK(call(op->ctx, op->entry, &x, 1, 0) == 3 * x + 1);
    return 0;
}

/* A read racing publication can pick either generation. Only a successful
 * close can invalidate this context. No call may observe a missing export. */
static THREAD_ENTRY read_versions(void *arg) {
    cfjit_ctx ctx = *(cfjit_ctx *)arg;
    const int64_t x = 5;
    park_callback();
    for (int i = 0; i < 4096; i++) {
        int64_t out = INT64_MIN;
        int64_t rc = cfjit_call_i64v(ctx, "compute", &x, 1, &out, NULL, 0);
        if (rc == -1) {
            CHECK(out == INT64_MIN && cfjit_owner_drain(ctx) == -1);
            return 0;
        }
        CHECK(rc == 0 && (out == 3 * x + 1 || out == 3 * x + 100));
    }
    return 0;
}

static void race_close(cfjit_ctx ctx, int64_t current,
                       struct artifact first, struct artifact second) {
    test_thread t = start_call(read_versions, &ctx);
    release_call();
    for (int i = 0; i < 8; i++) {
        struct artifact image = i % 2 ? second : first;
        current = cfjit_owner_replace(ctx, current, image.data, image.size, NULL, 0);
        CHECK(current > 0);
    }
    int64_t rc = cfjit_close(ctx);
    CHECK(rc == 0 || rc == -6);
    join_call(t);
    if (rc == -6) CHECK(!cfjit_close(ctx));
    CHECK(cfjit_close(ctx) == -1);
}

static void check_overlap(struct artifact first, struct artifact second,
                          int managed, int stateful) {
    cfjit_ctx ctx = managed ? cfjit_owner_new() : cfjit_new();
    CHECK(ctx > 0);
    unary scale = blocking_scale;
    void *callback;
    memcpy(&callback, &scale, sizeof callback);
    if (managed) CHECK(!cfjit_register_parallel(ctx, "host_scale", callback));
    else CHECK(!cfjit_register(ctx, "host_scale", callback));
    char err[200];
    int64_t old = cfjit_load(ctx, first.data, first.size, err, sizeof err);
    CHECK(old > 0);
    if (managed) CHECK(!cfjit_unsafe_sym(ctx, "compute"));
    struct invocation op = {ctx, stateful ? "compute_stateful" : "compute"};
    test_thread t = start_call(invoke, &op);

    CHECK(cfjit_close(ctx) == -6);
    cfjit_free(ctx);
    CHECK(cfjit_unload(ctx, old) == -2);
    CHECK(cfjit_replace(ctx, old, second.data, second.size, err, sizeof err) == -6);
    CHECK(err[0]);
    const int64_t x = 5;
    int64_t fresh;
    if (managed) {
        CHECK(cfjit_owner_replace(ctx, old, second.data, 3, err, sizeof err) == -1);
        CHECK(cfjit_owner_drain(ctx) == 0);
        if (stateful) call(ctx, "compute", &x, 1, -6);
        else CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 1);
        fresh = cfjit_owner_replace(ctx, old, second.data, second.size, err, sizeof err);
        CHECK(fresh > 0 && fresh != old);
        CHECK(cfjit_owner_drain(ctx) == -6 && cfjit_close(ctx) == -6);
        if (stateful) call(ctx, "compute", &x, 1, -6);
        else CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 100);
        release_call();
        join_call(t);
        CHECK(cfjit_owner_drain(ctx) == 0);
    } else {
        call(ctx, "compute", &x, 1, -6);
        CHECK(cfjit_owner_replace(ctx, old, second.data, second.size, err, sizeof err) == -1);
        release_call();
        join_call(t);
        fresh = cfjit_replace(ctx, old, second.data, second.size, err, sizeof err);
        CHECK(fresh > 0 && fresh != old);
        CHECK(cfjit_unload(ctx, old) == 0);
    }
    CHECK(cfjit_unload(ctx, old) == -1);
    CHECK(call(ctx, "compute", &x, 1, 0) == 3 * x + 100);
    if (managed && !stateful) race_close(ctx, fresh, first, second);
    else CHECK(cfjit_close(ctx) == 0);
    call(ctx, "compute", &x, 1, -1);
}
#endif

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
#if defined(CFJIT_THREADED) && !defined(CFJIT_LEGACY_PROCESS_ABI)
    check_process_abi();
#endif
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

#ifdef CFJIT_THREADED
    int64_t mapped[8];
    CHECK(!cfjit_map_i64(ctx, "transform", args, 8, mapped, 3, err, sizeof err));
    for (int i = 0; i < 8; i++) CHECK(mapped[i] == args[i] * 7 - 11);
#endif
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
#ifdef CFJIT_THREADED
    /* Run fork-based probes before creating any threads. */
    check_overlap(first, second, 0, 0);
    check_overlap(first, second, 1, 0);
    check_overlap(first, second, 1, 1);
    puts("PASS concurrent calls, busy close, replacement and deferred reclamation");
#endif
    free(first.data);
    free(second.data);
    puts("ok");
    return 0;
}
