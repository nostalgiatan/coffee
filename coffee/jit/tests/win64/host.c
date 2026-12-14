/* MinGW-w64, no import library. Run host.exe cfjit.dll first.cflib second.cflib. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cfjit.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); _Exit(1); \
} } while (0)
#define EXPECT(expr, want) do { int64_t got_ = (expr), want_ = (want); \
    if (got_ != want_) { \
        fprintf(stderr, "FAIL line %d: %s got %" PRId64 ", want %" PRId64 "\n", \
                __LINE__, #expr, got_, want_); _Exit(1); \
    } \
} while (0)

/* Borrow signatures from the public header without linking any cfjit symbol. */
#define API(X) X(new) X(close) X(free) X(register) X(register_parallel) X(load) \
               X(unload) X(replace) X(call_i64v) X(call_void) X(map_i64) X(unsafe_sym)
#define DECLARE(name) static __typeof__(&cfjit_##name) jit_##name;
API(DECLARE)
#undef DECLARE

static HMODULE open_jit(const char *path) {
    HMODULE dll = LoadLibraryA(path);
    if (!dll) {
        fprintf(stderr, "LoadLibraryA(%s) failed: %lu\n", path, GetLastError());
        _Exit(1);
    }
#define BIND(name) do { \
    FARPROC address = GetProcAddress(dll, "cfjit_" #name); \
    if (!address) { fprintf(stderr, "Missing cfjit_" #name "\n"); _Exit(1); } \
    _Static_assert(sizeof address == sizeof jit_##name, "function pointer size"); \
    memcpy(&jit_##name, &address, sizeof address); \
} while (0);
    API(BIND)
#undef BIND
    return dll;
}

struct artifact { void *data; int64_t size; };

static struct artifact read_cflib(const char *path) {
    FILE *file = fopen(path, "rb");
    CHECK(file && fseek(file, 0, SEEK_END) == 0);
    long n = ftell(file);
    CHECK(n > 3 && fseek(file, 0, SEEK_SET) == 0);
    void *data = malloc(n);
    CHECK(data && fread(data, 1, n, file) == (size_t)n);
    CHECK(fclose(file) == 0);
    return (struct artifact){data, n};
}

static int64_t load_module(cfjit_ctx ctx, struct artifact image) {
    char err[200] = {0};
    int64_t id = jit_load(ctx, image.data, image.size, err, sizeof err);
    if (id <= 0) fprintf(stderr, "load: %.200s\n", err);
    CHECK(id > 0);
    return id;
}

static int64_t call(cfjit_ctx ctx, const char *name, const int64_t *args, int64_t n,
                    int64_t status) {
    char err[200];
    memset(err, '!', sizeof err);
    int64_t out = INT64_MIN;
    int64_t rc = jit_call_i64v(ctx, name, args, n, &out, err, sizeof err);
    if (rc != status) fprintf(stderr, "%s: %.200s\n", name, err);
    EXPECT(rc, status);
    if (status) {
        EXPECT(out, INT64_MIN);
        CHECK(err[0] && memchr(err, 0, sizeof err));
    } else {
        CHECK(!err[0]);
    }
    return out;
}

static void check_vectors(cfjit_ctx a, cfjit_ctx b) {
    char err[200] = "!";
    const int64_t wide = INT64_C(4294967296);
    const int64_t args[] = {1 + wide, 2, 3, 4, 5, 6, 7, 8 - wide, 9};
    const int64_t want = 204 - 7 * wide; /* sum of squares plus the two wide terms */
    EXPECT(call(a, "state", NULL, 0, 0), 0);
    EXPECT(call(a, "eight", args, 8, 0), want);
    EXPECT(jit_call_void(a, "store_eight", args, 8, err, sizeof err), 0);
    CHECK(!err[0]);
    EXPECT(call(a, "state", NULL, 0, 0), want);
    EXPECT(call(b, "state", NULL, 0, 0), 0);
    EXPECT(call(b, "compute", args, 1, 0), 3 * args[0] + 1);

    call(a, "eight", args, 9, -1);
    call(a, "eight", args, 7, -2);
    call(a, "compute", NULL, 1, -1);
    call(a, "missing", NULL, 0, -2);
    call(a, "host_scale", args, 1, -2);
    call(a, "clear", NULL, 0, -2);
    EXPECT(jit_call_void(a, "state", NULL, 0, err, sizeof err), -2);
    CHECK(err[0] && memchr(err, 0, sizeof err));
    EXPECT(call(a, "state", NULL, 0, 0), want);
    EXPECT(jit_call_void(a, "clear", NULL, 0, err, sizeof err), 0);
    CHECK(!err[0]);
    EXPECT(call(a, "state", NULL, 0, 0), 0);
}

static void check_map(cfjit_ctx ctx) {
    enum { N = 37 }; /* Uneven ranges, signed inputs wider than Win64 long. */
    int64_t in[N], out[N + 1];
    char err[200] = {0};
    for (int i = 0; i < N; ++i) in[i] = (i - 18) * INT64_C(4294967297);
    for (int i = 0; i <= N; ++i) out[i] = INT64_MIN;
    /* Even a reentrant callback is ineligible for a pure map. */
    EXPECT(jit_map_i64(ctx, "compute", in, N, out, 4, err, sizeof err), -2);
    CHECK(err[0] && memchr(err, 0, sizeof err));
    for (int i = 0; i < N; ++i) EXPECT(out[i], INT64_MIN);
    int64_t rc = jit_map_i64(ctx, "transform", in, N, out, 4, err, sizeof err);
    if (rc) fprintf(stderr, "map transform: %.200s\n", err);
    EXPECT(rc, 0);
    CHECK(!err[0]);
    for (int i = 0; i < N; ++i) {
        const int64_t x = (i - 18) * INT64_C(4294967297);
        if (in[i] != x || out[i] != 7 * x - 11) {
            fprintf(stderr, "map mismatch at index %d\n", i);
            EXPECT(in[i], x);
            EXPECT(out[i], 7 * x - 11);
        }
    }
    EXPECT(out[N], INT64_MIN);
}

/* Each calling thread signals its own event from inside the JIT callback.
 * No arrival can count twice, and the first cannot return before the second. */
struct parked {
    cfjit_ctx ctx;
    int64_t arg;
    HANDLE entered, resume, thread;
};
static _Thread_local struct parked *active;

static int64_t host_scale(int64_t x) {
    if (active) {
        EXPECT(x, active->arg);
        CHECK(SetEvent(active->entered));
        EXPECT(WaitForSingleObject(active->resume, 20000), WAIT_OBJECT_0);
    }
    return 3 * x;
}

static DWORD WINAPI invoke(void *arg) {
    active = arg;
    EXPECT(call(active->ctx, "compute", &active->arg, 1, 0), 3 * active->arg + 1);
    return 0;
}

static void park(struct parked *p) {
    p->entered = CreateEventA(NULL, FALSE, FALSE, NULL);
    p->resume = CreateEventA(NULL, FALSE, FALSE, NULL);
    CHECK(p->entered && p->resume);
    p->thread = CreateThread(NULL, 0, invoke, p, 0, NULL);
    CHECK(p->thread);
    EXPECT(WaitForSingleObject(p->entered, 10000), WAIT_OBJECT_0);
}

static void join(HANDLE thread, DWORD timeout) {
    DWORD code;
    DWORD rc = WaitForSingleObject(thread, timeout);
    if (rc == WAIT_TIMEOUT) {
        fprintf(stderr, "FAIL thread timed out after %lu ms\n", timeout);
        TerminateProcess(GetCurrentProcess(), 124);
    }
    EXPECT(rc, WAIT_OBJECT_0);
    CHECK(GetExitCodeThread(thread, &code));
    EXPECT(code, 0);
    CHECK(CloseHandle(thread));
}

static void finish(struct parked *p) {
    CHECK(SetEvent(p->resume));
    join(p->thread, 10000);
    CHECK(CloseHandle(p->entered));
    CHECK(CloseHandle(p->resume));
}

static void check_overlap(cfjit_ctx a, cfjit_ctx b, int64_t module, struct artifact next) {
    char err[200];
    int64_t x = 5;
    struct parked plain = {.ctx = b, .arg = 7};
    park(&plain);
    call(b, "compute", &x, 1, -6);
    EXPECT(call(a, "compute", &x, 1, 0), 16);
    finish(&plain);

    struct parked one = {.ctx = a, .arg = -11}, two = {.ctx = a, .arg = 13};
    park(&one);
    park(&two);
    EXPECT(jit_close(a), -6);
    EXPECT(jit_unload(a, module), -2);
    EXPECT(jit_replace(a, module, next.data, next.size, err, sizeof err), -6);
    EXPECT(jit_call_void(a, "clear", NULL, 0, err, sizeof err), -6);
    EXPECT(call(b, "compute", &x, 1, 0), 16);
    finish(&one);
    jit_free(a); /* Must leave the remaining reader and its context intact. */
    EXPECT(jit_close(a), -6);
    finish(&two);
    EXPECT(jit_call_void(a, "clear", NULL, 0, err, sizeof err), 0);
}

static void check_replace(cfjit_ctx a, cfjit_ctx b, int64_t old, struct artifact next) {
    char err[200] = {0};
    int64_t x = -INT64_C(5000000000);
    int64_t (*original)(int64_t) = jit_unsafe_sym(a, "compute");
    CHECK(original && !jit_unsafe_sym(a, "missing"));
    MEMORY_BASIC_INFORMATION page;
    CHECK(VirtualQuery((void *)original, &page, sizeof page));
    CHECK(page.State == MEM_COMMIT && page.Protect == PAGE_EXECUTE_READ);
    EXPECT(original(x), 3 * x + 1);
    EXPECT(jit_register_parallel(a, "alias", (void *)original), -1);
    EXPECT(jit_register(b, "alias", (void *)original), -1);

    EXPECT(jit_replace(a, old, next.data, 3, err, sizeof err), -1);
    CHECK(err[0] && memchr(err, 0, sizeof err));
    EXPECT(call(a, "compute", &x, 1, 0), 3 * x + 1);
    int64_t fresh = jit_replace(a, old, next.data, next.size, err, sizeof err);
    if (fresh <= 0) fprintf(stderr, "replace: %.200s\n", err);
    CHECK(fresh > 0 && fresh != old);
    EXPECT(call(a, "compute", &x, 1, 0), 3 * x + 100);
    EXPECT(call(b, "compute", &x, 1, 0), 3 * x + 1);
    CHECK(!jit_unsafe_sym(a, "state"));
    EXPECT(jit_replace(a, old, next.data, next.size, err, sizeof err), -1);
    /* The retired address is valid only until the explicit unload below. */
    EXPECT(original(x), 3 * x + 1);
    EXPECT(jit_unload(a, old), 0);
    CHECK(VirtualQuery((void *)original, &page, sizeof page) && page.State == MEM_FREE);
    EXPECT(jit_unload(a, old), -1);
    EXPECT(call(a, "compute", &x, 1, 0), 3 * x + 100);
    EXPECT(jit_unload(a, fresh), 0);
    CHECK(!jit_unsafe_sym(a, "compute"));
    call(a, "compute", &x, 1, -2);
}

static DWORD WINAPI run_tests(void *arg) {
    char **argv = arg;
    HMODULE dll = open_jit(argv[1]);
    CHECK(!GetProcAddress(dll, "cfjit_run_i64v_isolated"));
    CHECK(!GetProcAddress(dll, "cfjit_run"));
    struct artifact first = read_cflib(argv[2]), second = read_cflib(argv[3]);
    char err[200] = {0};
    cfjit_ctx a = jit_new(), b = jit_new();
    CHECK(a > 0 && b > 0 && a != b);
    EXPECT(jit_register_parallel(a, "host_scale", (void *)host_scale), 0);
    int64_t ma = load_module(a, first);
    /* A's registration must not resolve B's import. Retry on the same B. */
    EXPECT(jit_load(b, first.data, first.size, err, sizeof err), -4);
    CHECK(memchr(err, 0, sizeof err) && strstr(err, "host_scale"));
    EXPECT(jit_register(b, "host_scale", (void *)host_scale), 0);
    int64_t mb = load_module(b, first);
    CHECK(ma != mb);
    EXPECT(jit_unload(b, ma), -1);

    check_vectors(a, b);
    check_map(a);
    check_overlap(a, b, ma, second);
    check_replace(a, b, ma, second);

    EXPECT(jit_close(a), 0);
    EXPECT(jit_close(a), -1);
    EXPECT(call(b, "state", NULL, 0, 0), 0);
    jit_free(b); /* Close with a live module. */
    EXPECT(jit_close(b), -1);
    cfjit_ctx c = jit_new();
    CHECK(c > 0 && c != a && c != b);
    call(a, "state", NULL, 0, -1);
    CHECK(!jit_unsafe_sym(b, "compute"));
    EXPECT(jit_register(c, "host_scale", (void *)host_scale), 0);
    int64_t mc = load_module(c, first);
    CHECK(mc != ma && mc != mb);
    EXPECT(jit_unload(c, mb), -1);
    EXPECT(call(c, "state", NULL, 0, 0), 0);
    EXPECT(jit_close(c), 0);
    free(first.data);
    free(second.data);
    CHECK(FreeLibrary(dll));
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: host.exe cfjit.dll first.cflib second.cflib\n");
        return 2;
    }
    /* Bound even a deadlock inside the DLL, including load, map and close. */
    HANDLE suite = CreateThread(NULL, 0, run_tests, argv, 0, NULL);
    CHECK(suite);
    join(suite, 60000);
    puts("ok");
    return 0;
}
