/* Internal implementation. The only address comes from a checked pin.
 * The host sees a non-recycled token, never the address or a frame pointer. */
#ifndef CFJIT_SCOPE_DISPATCH_H
#define CFJIT_SCOPE_DISPATCH_H
#include <stdint.h>
#include <stddef.h>
#include "f64_dispatch.h"

struct scope_frame {
    int64_t token, kind, argc, address;
    int busy;
};
#ifdef _WIN32
#define SCOPE_LOCAL
static __declspec(thread) struct scope_frame *scope_top;
#else
#define SCOPE_LOCAL __attribute__((visibility("hidden")))
static _Thread_local struct scope_frame *scope_top;
#endif

SCOPE_LOCAL void cfjit_scope_run(int64_t token, int64_t kind, int64_t argc, int64_t address,
                                 void (*callback)(int64_t, void *), void *user) {
    struct scope_frame frame = {token, kind, argc, address, 0};
    struct scope_frame *parent = scope_top;
    scope_top = &frame;
    callback(token, user);
    scope_top = parent;
}

SCOPE_LOCAL int64_t cfjit_scope_invalidate(int64_t token) {
    struct scope_frame *f = scope_top;
    if (!f || token <= 0 || f->token != token) return -2;
    if (f->busy) return -6;
    f->token = 0;
    return 0;
}

static inline int64_t scope_integer(uintptr_t code, const int64_t *a, int64_t n) {
    typedef int64_t I;
    switch (n) {
    case 0: return ((I (*)(void))code)();
    case 1: return ((I (*)(I))code)(a[0]);
    case 2: return ((I (*)(I,I))code)(a[0],a[1]);
    case 3: return ((I (*)(I,I,I))code)(a[0],a[1],a[2]);
    case 4: return ((I (*)(I,I,I,I))code)(a[0],a[1],a[2],a[3]);
    case 5: return ((I (*)(I,I,I,I,I))code)(a[0],a[1],a[2],a[3],a[4]);
    case 6: return ((I (*)(I,I,I,I,I,I))code)(a[0],a[1],a[2],a[3],a[4],a[5]);
    case 7: return ((I (*)(I,I,I,I,I,I,I))code)(a[0],a[1],a[2],a[3],a[4],a[5],a[6]);
    default: return ((I (*)(I,I,I,I,I,I,I,I))code)(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]);
    }
}

SCOPE_LOCAL int64_t cfjit_scope_apply(int64_t token, int64_t kind, const void *args,
                                     int64_t argc, int64_t rows, void *out) {
    struct scope_frame *f = scope_top;
    if (!f || token <= 0 || token != f->token) return -2;
    if (f->busy) return -6;
    if (kind != f->kind || argc != f->argc) return -2;
    if (!out || (argc && !args) || rows < 1 || rows > INT64_MAX / 8 ||
        (argc && rows > INT64_MAX / 8 / argc)) return -1;
    if (argc && rows > 1) {
        uintptr_t in = (uintptr_t)args, dst = (uintptr_t)out;
        if (dst >= in ? dst - in < (uintptr_t)rows * argc * 8 :
                        in - dst < (uintptr_t)rows * 8) return -1;
    }
    /* One exclusive reservation cannot be entered recursively through a
     * guest callback. No registry mutex is held across any guest call. */
    f->busy = 1;
    if (kind == 1) {
        const int64_t *a = args;
        for (int64_t i = 0; i < rows; i++)
            ((int64_t *)out)[i] = scope_integer((uintptr_t)f->address, argc ? a + i * argc : NULL, argc);
    } else {
        const double *a = args;
        for (int64_t i = 0; i < rows; i++)
            cfjit_dispatch_f64(f->address, argc ? a + i * argc : NULL, argc, (double *)out + i);
    }
    f->busy = 0;
    return 0;
}
#undef SCOPE_LOCAL
#endif
