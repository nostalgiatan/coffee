/* Private ABI bridge for the threaded runtime. The Coffee registry has
 * already checked the full signature and reserved this generation. */
#ifndef CFJIT_F64_DISPATCH_H
#define CFJIT_F64_DISPATCH_H
#include <float.h>
#include <stdint.h>

_Static_assert(sizeof(double) == 8 && FLT_RADIX == 2 && DBL_MANT_DIG == 53 &&
               DBL_MAX_EXP == 1024, "cfjit requires IEEE binary64 doubles");

#ifndef _WIN32
__attribute__((visibility("hidden")))
#endif
int64_t cfjit_dispatch_f64(int64_t address, const double *args, int64_t argc, double *out) {
    typedef double (*fn0)(void);
    typedef double (*fn1)(double);
    typedef double (*fn2)(double, double);
    typedef double (*fn3)(double, double, double);
    typedef double (*fn4)(double, double, double, double);
    uintptr_t code = (uintptr_t)address;
    switch (argc) {
        case 0: *out = ((fn0)code)(); break;
        case 1: *out = ((fn1)code)(args[0]); break;
        case 2: *out = ((fn2)code)(args[0], args[1]); break;
        case 3: *out = ((fn3)code)(args[0], args[1], args[2]); break;
        case 4: *out = ((fn4)code)(args[0], args[1], args[2], args[3]); break;
        default: return 0;
    }
    return 1;
}
#endif
