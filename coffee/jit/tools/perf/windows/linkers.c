/* One process measures one DLL. No import library, no worker or owner
 * required. Use the same executable and the same verified CFL2 everywhere. */
#include "probe.h"
#include <inttypes.h>
#include "../../../include/cfjit.h"

typedef int64_t (*bind_fn)(int64_t, const char *, int64_t, cfjit_bound_i64 *, char *, int64_t);
typedef int64_t (*bound_fn)(int64_t, const cfjit_bound_i64 *, const int64_t *, int64_t,
                            int64_t *, char *, int64_t);
enum { HOT = 1024, SAMPLES = 50 };

int wmain(int argc, wchar_t **argv) {
    CHECK(argc == 3);
    LARGE_INTEGER freq;
    CHECK(QueryPerformanceFrequency(&freq));
    long size;
    void *data = read_image("image.cflib", &size);
    int64_t begin = tick();
    HMODULE lib = LoadLibraryW(argv[1]);
    CHECK(lib);
    int64_t opened = tick();
    new_fn create = (new_fn)GetProcAddress(lib, "cfjit_new");
    load_fn load = (load_fn)GetProcAddress(lib, "cfjit_load");
    call_fn call = (call_fn)GetProcAddress(lib, "cfjit_call_i64v");
    bind_fn bind_entry = (bind_fn)GetProcAddress(lib, "cfjit_bind_i64");
    bound_fn invoke = (bound_fn)GetProcAddress(lib, "cfjit_call_bound_i64v");
    close_fn retire = (close_fn)GetProcAddress(lib, "cfjit_close");
    CHECK(create && load && call && bind_entry && invoke && retire);
    int64_t resolved = tick();
    int width = _wtoi(argv[2]);
    CHECK(width == 1 || width == 512);
    printf("clock,%" PRId64 ",%" PRId64 ",%" PRId64 "\n",
           (int64_t)freq.QuadPart, opened - begin, resolved - opened);
    char error[512] = {0}, key[64];
    for (int i = 0; i <= SAMPLES; ++i) {
        int index = (71 * i) % width;
        CHECK(snprintf(key, sizeof key, "demand_entry_%05d", index) == 18);
        int64_t arg = i - 25, value = 0;
        cfjit_bound_i64 binding;
        int64_t start = tick();
        int64_t h = create();
        int64_t created = tick();
        CHECK(h > 0);
        int64_t module = load(h, data, size, error, sizeof error);
        int64_t loaded = tick();
        if (module <= 0) fprintf(stderr, "load: %s\n", error);
        CHECK(module > 0);
        int64_t status = call(h, key, &arg, 1, &value, error, sizeof error);
        int64_t returned = tick();
        CHECK(!status && value == 7 * arg + index + 1);
        CHECK(!bind_entry(h, key, 1, &binding, error, sizeof error));
        int64_t bound = tick();
        for (int j = 0; j < HOT; ++j) {
            ++arg;
            CHECK(!invoke(h, &binding, &arg, 1, &value, error, sizeof error));
            CHECK(value == 7 * arg + index + 1);
        }
        int64_t done = tick();
        CHECK(!retire(h));
        int64_t closed = tick();
        CHECK(invoke(h, &binding, &arg, 1, &value, error, sizeof error) == -1);
        printf("%d,%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%" PRId64 ",%d\n",
               i, created - start, loaded - created, returned - loaded, bound - returned,
               done - bound, closed - done, HOT);
    }
    free(data);
    int64_t before = tick();
    CHECK(FreeLibrary(lib));
    printf("unload,%" PRId64 "\n", tick() - before);
    return fflush(stdout) || ferror(stdout);
}
