/* Linux x86-64, single thread. Load only the trusted fixture built beside us. */
#include "api.h"
#include <dlfcn.h>
#include <stdio.h>

static int check(const struct scale_api *api) {
    return api && api->major == 1 && api->bytes >= sizeof *api && api->apply &&
           api->apply(-5) == -8 && api->apply(INT64_C(4294967297)) == INT64_C(12884901898) &&
           api->apply(11) + 2 == 42;
}

static int check_loaded(void *module, const struct scale_api *builtin) {
    scale_query *query = (scale_query *)dlsym(module, "coffee_scale_query_v1");
    if (!query || query(2, sizeof *builtin) || query(1, UINT32_MAX)) return 0;
    const struct scale_api *loaded = query(1, sizeof *builtin);
    /* Distinct code addresses ensure the plugin did not bind back to the host. */
    return check(loaded) && loaded->apply != builtin->apply && check(builtin);
}

int main(void) {
    const struct scale_api *builtin = coffee_scale_query_v1(1, sizeof *builtin);
    if (!check(builtin)) return 1;
    void *module = dlopen("./shared/libscale.so", RTLD_NOW | RTLD_LOCAL);
    if (!module) {
        fprintf(stderr, "%s\n", dlerror());
        return 2;
    }
    int ok = check_loaded(module, builtin);
    /* The loaded table and all calls using it are out of scope. */
    if (dlclose(module) != 0 || !ok || !check(builtin)) return 3;
    puts("PASS built-in and loaded tables, ABI rejection, return to built-in");
    return 0;
}
