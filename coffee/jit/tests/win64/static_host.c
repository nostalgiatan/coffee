/* Execute without a compiler, worker, source files or cfjit.dll. */
#include "cfjit.h"
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

static char err[512];
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "static_host.c:%d: %s (%s)\n", __LINE__, #expr, err); exit(1); \
} } while (0)

enum { COUNT = 65536 };
static int64_t inputs[COUNT], outputs[COUNT];

int main(void) {
    const char unit[] = "c def transform(x: int) -> int: return 8 * x + 28\n";
    const int64_t required = CFJIT_CAP_OWNER | CFJIT_CAP_SOURCE | CFJIT_CAP_THREADED;
    CHECK(!GetModuleHandleW(L"cfjit.dll"));
    CHECK((cfjit_caps() & required) == required);
    cfjit_ctx ctx = cfjit_owner_new();
    CHECK(ctx > 0);
    int64_t mod = cfjit_load_source(ctx, unit, sizeof unit - 1, err, sizeof err);
    CHECK(mod > 0);
    cfjit_bound_i64 key;
    CHECK(!cfjit_bind_i64(ctx, "transform", 1, &key, err, sizeof err));
    CHECK(cfjit_load_source(ctx, "?", 1, err, sizeof err) == -101);
    for (int i = 0; i < COUNT; ++i) inputs[i] = i - COUNT / 2;
    CHECK(!cfjit_map_bound_i64(ctx, &key, inputs, COUNT, outputs, 4, err, sizeof err));
    for (int i = 0; i < COUNT; ++i) CHECK(outputs[i] == 8 * inputs[i] + 28);
    CHECK(!cfjit_unload(ctx, mod));
    int64_t out = 45;
    CHECK(cfjit_call_bound_i64v(ctx, &key, inputs, 1, &out, err, sizeof err) == -2);
    CHECK(out == 45);
    CHECK(!cfjit_close(ctx));
    CHECK(!GetModuleHandleW(L"cfjit.dll"));
    puts("PASS static host, source rollback, parallel map and stale binding");
    return 0;
}
