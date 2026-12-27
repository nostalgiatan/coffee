/* Keep all DLLs out of the executable's import table. Each cycle resolves
 * symbols, checks the first result, runs hot calls and unloads the DLL.
 * Native direct calls below QPC resolution may legitimately take zero ticks. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

typedef int64_t (*mix_fn)(int64_t);
typedef int64_t (*new_fn)(void);
typedef int64_t (*load_fn)(int64_t, const void *, int64_t, char *, int64_t);
typedef int64_t (*call_fn)(int64_t, const char *, const int64_t *, int64_t,
                           int64_t *, char *, int64_t);
typedef int64_t (*close_fn)(int64_t);

enum { CALLS = 4096, ROUNDS = 16 };
extern int64_t clang_mix(int64_t);
static double tick_ns;
static int64_t expected[CALLS], actual[CALLS];

static int64_t tick(void) {
    LARGE_INTEGER t;
    CHECK(QueryPerformanceCounter(&t));
    return t.QuadPart;
}

static void cycle(const char *engine, const char *dll, const void *data, long size,
                  int emit) {
    char error[512];
    new_fn create = NULL;
    load_fn load = NULL;
    call_fn call = NULL;
    close_fn close_ctx = NULL;
    mix_fn mix = NULL;
    int64_t ctx = 0, arg = 73, result = 0;
    int64_t start = tick();
    HMODULE lib = LoadLibraryA(dll);
    CHECK(lib);
    int64_t opened = tick();
    if (data) {
        create = (new_fn)GetProcAddress(lib, "cfjit_owner_new");
        load = (load_fn)GetProcAddress(lib, "cfjit_load");
        call = (call_fn)GetProcAddress(lib, "cfjit_call_i64v");
        close_ctx = (close_fn)GetProcAddress(lib, "cfjit_close");
        CHECK(create && load && call && close_ctx);
    } else {
        const char *symbol = !strcmp(engine, "clang") ? "clang_mix" : "coffee_mix";
        mix = (mix_fn)GetProcAddress(lib, symbol);
        CHECK(mix);
    }
    int64_t resolved = tick();
    if (data) {
        ctx = create();
        CHECK(ctx > 0);
    }
    int64_t created = tick();
    if (data) CHECK(load(ctx, data, size, error, sizeof error) > 0);
    int64_t ready = tick();
    if (data) CHECK(!call(ctx, "coffee_mix", &arg, 1, &result, error, sizeof error));
    else result = mix(arg);
    int64_t first = tick();
    CHECK(result == expected[arg]);
    int64_t begin = tick();
    if (data) {
        for (int64_t i = 0; i < CALLS; ++i)
            CHECK(!call(ctx, "coffee_mix", &i, 1, actual + i, error, sizeof error));
    } else {
        for (int64_t i = 0; i < CALLS; ++i) actual[i] = mix(i);
    }
    int64_t hot = tick();
    CHECK(!memcmp(expected, actual, sizeof actual));
    int64_t end = tick();
    if (data) CHECK(!close_ctx(ctx));
    int64_t closed = tick();
    CHECK(FreeLibrary(lib));
    int64_t freed = tick();
    if (!emit) return;
    printf("%s_cold_open %.3f\n", engine, (opened - start) * tick_ns);
    printf("%s_cold_resolve %.3f\n", engine, (resolved - opened) * tick_ns);
    printf("%s_first_ffi %.3f\n", engine, (first - ready) * tick_ns);
    printf("%s_open_to_result %.3f\n", engine, (first - start) * tick_ns);
    printf("%s_hot_call %.6f\n", engine, (hot - begin) * tick_ns / CALLS);
    printf("%s_free_library %.3f\n", engine, (freed - closed) * tick_ns);
    if (data) {
        printf("owner_new_ns %.3f\n", (created - resolved) * tick_ns);
        printf("load_ns %.3f\n", (ready - created) * tick_ns);
        printf("close_ns %.3f\n", (closed - end) * tick_ns);
        printf("dynamic_teardown %.3f\n", (freed - end) * tick_ns);
        printf("dynamic_cycle %.3f\n", (first - start + freed - end) * tick_ns);
    }
}

static double cpu_ms(FILETIME t) {
    return ((double)t.dwHighDateTime * 4294967296.0 + t.dwLowDateTime) / 10000.0;
}

int main(void) {
    LARGE_INTEGER freq;
    CHECK(QueryPerformanceFrequency(&freq));
    tick_ns = 1e9 / freq.QuadPart;
    FILE *f = fopen("work.cflib", "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    long bytes = ftell(f);
    CHECK(bytes > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc((size_t)bytes);
    CHECK(data && fread(data, 1, (size_t)bytes, f) == (size_t)bytes && !fclose(f));
    for (int i = 0; i < CALLS; ++i) expected[i] = clang_mix(i);
    const char *labels[] = {"clang", "aot", "jit"};
    const char *dlls[] = {".\\reference.dll", ".\\aot.dll", ".\\cfjit.dll"};
    HANDLE self = GetCurrentProcess();
    DWORD before = 0, after;
    for (int r = 0; r < ROUNDS + 3; ++r) {
        if (r == 3) CHECK(GetProcessHandleCount(self, &before));
        for (int i = 0; i < 3; ++i) {
            int type = (i + r) % 3;
            cycle(labels[type], dlls[type], type == 2 ? data : NULL, bytes, r >= 3);
        }
    }
    free(data);
    CHECK(GetProcessHandleCount(self, &after));
    CHECK(before == after);
    PROCESS_MEMORY_COUNTERS_EX mem = {0};
    FILETIME created, exit_time, system, user;
    CHECK(GetProcessMemoryInfo(self, (PROCESS_MEMORY_COUNTERS *)&mem, sizeof mem));
    CHECK(GetProcessTimes(self, &created, &exit_time, &system, &user));
    printf("resource %lu %lu %zu %zu %.3f %.3f %.6f\n", before, after,
           (size_t)mem.PeakWorkingSetSize, (size_t)mem.PrivateUsage,
           cpu_ms(user), cpu_ms(system), tick_ns);
    return fflush(stdout) || ferror(stdout);
}
