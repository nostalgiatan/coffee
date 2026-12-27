/* Win64 counterpart of ../first.c. Report raw QPC counts to the launcher. */
#include "probe.h"
#include <inttypes.h>

typedef int64_t (*total_fn)(int64_t, int64_t);

int main(int argc, char **argv) {
    int64_t entered = tick();
    CHECK(argc == 3 || argc == 4);
    int64_t args[] = {atoll(argv[2]), 37};
    CHECK(args[0] >= 0 && args[0] < 1000000);
    int64_t result = 0, resolved, ready, returned;
    int64_t start = tick();
    HMODULE lib = LoadLibraryA(argv[1]);
    CHECK(lib);
    int64_t opened = tick();
    if (argc == 3) {
        total_fn fn = (total_fn)GetProcAddress(lib, "line_total");
        CHECK(fn);
        resolved = ready = tick();
        result = fn(args[0], args[1]);
        returned = tick();
    } else {
        new_fn create = (new_fn)GetProcAddress(lib, "cfjit_owner_new");
        load_fn load = (load_fn)GetProcAddress(lib, "cfjit_load");
        call_fn call = (call_fn)GetProcAddress(lib, "cfjit_call_i64v");
        close_fn close_ctx = (close_fn)GetProcAddress(lib, "cfjit_close");
        CHECK(create && load && call && close_ctx);
        resolved = tick();
        long size;
        void *data = read_image(argv[3], &size);
        char error[512];
        int64_t ctx = create();
        CHECK(ctx > 0 && load(ctx, data, size, error, sizeof error) > 0);
        free(data);
        ready = tick();
        int64_t rc = call(ctx, "line_total", args, 2, &result, error, sizeof error);
        returned = tick();
        CHECK(!rc && !close_ctx(ctx));
    }
    CHECK(result == args[0] * args[1] + 17 && FreeLibrary(lib));
    printf("%" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 " %" PRId64 "\n",
           entered, start, opened, resolved, ready, returned);
    return fflush(stdout) || ferror(stdout);
}
