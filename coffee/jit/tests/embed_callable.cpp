// Pass the same bound_fixture.cflib used by embed_scope.c.
#include "cfjit.h"
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#define CHECK(cond) do { if (!(cond)) std::abort(); } while (0)

static void add_rows(cfjit_scope token, void *user) {
    const auto add = cfjit_i64_binary_from_scope(token);
    int64_t total = 0;
    for (int64_t i = 1; i <= 10; ++i) CHECK(add(total, i, &total) == 0);
    CHECK(total == 55);
    *static_cast<cfjit_i64_binary *>(user) = add;
}

static void subtract(cfjit_scope token, void *) {
    const auto sub = cfjit_f64_binary_from_scope(token);
    double out = 0;
    CHECK(sub(5., 1.25, &out) == 0 && out == 3.75);
    CHECK(cfjit_scope_revoke(token) == 0);
    CHECK(sub(1., 2., &out) == -2 && out == 3.75);
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<char> image((std::istreambuf_iterator<char>(in)), {});
    CHECK(!image.empty());
    const auto ctx = cfjit_owner_new();
    CHECK(ctx > 0);
    const auto module = cfjit_load(ctx, image.data(), static_cast<int64_t>(image.size()), nullptr, 0);
    CHECK(module > 0);
    cfjit_i64_binary expired{};
    CHECK(!cfjit_with_scope(ctx, module, "two", cfjit_scope_i64(2), add_rows, &expired, nullptr, 0));
    int64_t out = 77;
    CHECK(expired(1, 2, &out) == -2 && out == 77);
    CHECK(!cfjit_with_scope(ctx, module, "fp2", cfjit_scope_f64(2), subtract, nullptr, nullptr, 0));
    CHECK(!cfjit_close(ctx));
}
