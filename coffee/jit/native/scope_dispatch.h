/* Internal implementation. The only address comes from a checked pin.
 * The host sees a non-recycled token, never the address or a frame pointer. */
#ifndef CFJIT_SCOPE_DISPATCH_H
#define CFJIT_SCOPE_DISPATCH_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#elif defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#include "f64_dispatch.h"

struct scope_frame {
    int64_t token, signature, address;
    uint64_t multiplier, bias;
    int plan;
    int busy;
};
#ifdef _WIN32
#define SCOPE_LOCAL
/* Export by name and ordinal via cfjit.def. */
#define SCOPE_PUBLIC
#else
#define SCOPE_LOCAL __attribute__((visibility("hidden")))
#define SCOPE_PUBLIC __attribute__((visibility("default")))
#endif
#ifdef _MSC_VER
static __declspec(thread) struct scope_frame scope_top;
#else
static _Thread_local struct scope_frame scope_top;
#endif

SCOPE_LOCAL void cfjit_scope_run(int64_t token, int64_t signature, int64_t address,
                                 void (*callback)(int64_t, void *), void *user,
                                 int64_t affine, int64_t multiplier, int64_t bias) {
    if (signature == 258) {
        if (affine < 3 || affine > 8) affine = 0;
    } else if (!((signature == 256 && affine == 2) || (signature == 257 && affine == 1))) {
        affine = 0;
    }
    struct scope_frame frame = {token, signature, address,
                                (uint64_t)multiplier, (uint64_t)bias, (int)affine, 0};
    struct scope_frame parent = scope_top;
    scope_top = frame;
    callback(token, user);
    scope_top = parent;
}

SCOPE_LOCAL int64_t cfjit_scope_invalidate(int64_t token) {
    struct scope_frame *f = &scope_top;
    if (token <= 0 || f->token != token) return -2;
    if (f->busy) return -6;
    f->token = 0;
    return 0;
}

/* Only for the proven unary chain. Keep all arithmetic modulo 2^64.
 * SSE2 has a 32x32->64 multiply. Both high halves multiplied together
 * disappear modulo 2^64, so three products suffice per pair. */
static inline void scope_affine_rows(const int64_t *src, int64_t *dst, int64_t count,
                                     uint64_t factor, uint64_t bias) {
    /* Select the translation once per column. A separate loop avoids
     * a multiplier test in every pair on compilers that keep the branch.
     * The gate has already established exact aliasing or disjoint rows. */
    if (factor == 1) {
        int64_t j = 0;
#if defined(__SSE2__) || defined(_M_X64)
        const __m128i add = _mm_set1_epi64x((int64_t)bias);
        for (; count - j >= 8; j += 8) {
            __m128i a = _mm_loadu_si128((const __m128i *)(src + j));
            __m128i b = _mm_loadu_si128((const __m128i *)(src + j + 2));
            __m128i c = _mm_loadu_si128((const __m128i *)(src + j + 4));
            __m128i d = _mm_loadu_si128((const __m128i *)(src + j + 6));
            _mm_storeu_si128((__m128i *)(dst + j), _mm_add_epi64(a, add));
            _mm_storeu_si128((__m128i *)(dst + j + 2), _mm_add_epi64(b, add));
            _mm_storeu_si128((__m128i *)(dst + j + 4), _mm_add_epi64(c, add));
            _mm_storeu_si128((__m128i *)(dst + j + 6), _mm_add_epi64(d, add));
        }
#elif defined(__aarch64__) && defined(__ARM_NEON)
        const uint64x2_t add = vdupq_n_u64(bias);
        for (; count - j >= 8; j += 8) {
            uint64x2_t a = vreinterpretq_u64_s64(vld1q_s64(src + j));
            uint64x2_t b = vreinterpretq_u64_s64(vld1q_s64(src + j + 2));
            uint64x2_t c = vreinterpretq_u64_s64(vld1q_s64(src + j + 4));
            uint64x2_t d = vreinterpretq_u64_s64(vld1q_s64(src + j + 6));
            vst1q_s64(dst + j, vreinterpretq_s64_u64(vaddq_u64(a, add)));
            vst1q_s64(dst + j + 2, vreinterpretq_s64_u64(vaddq_u64(b, add)));
            vst1q_s64(dst + j + 4, vreinterpretq_s64_u64(vaddq_u64(c, add)));
            vst1q_s64(dst + j + 6, vreinterpretq_s64_u64(vaddq_u64(d, add)));
        }
#endif
        for (; j < count; ++j) {
            uint64_t result = (uint64_t)src[j] + bias;
            memcpy(dst + j, &result, sizeof result);
        }
        return;
    }
    int64_t i = 0;
#if defined(__SSE2__) || defined(_M_X64)
    __m128i add = _mm_set1_epi64x((int64_t)bias);
    /* A power-of-two factor needs only one packed shift. Compute the
     * shift count once per column. Keep the odd tail in the common loop. */
    if (factor > 1 && !(factor & (factor - 1))) {
        int bits = 0;
        for (uint64_t f = factor; f > 1; f >>= 1) ++bits;
        __m128i amount = _mm_cvtsi32_si128(bits);
        /* Load a full 64-byte block before storing. The gate admits only
         * equal or disjoint spans. Keep the pair and scalar tails below. */
        for (; i + 7 < count; i += 8) {
            __m128i a = _mm_loadu_si128((const __m128i *)(src + i));
            __m128i b = _mm_loadu_si128((const __m128i *)(src + i + 2));
            __m128i c = _mm_loadu_si128((const __m128i *)(src + i + 4));
            __m128i d = _mm_loadu_si128((const __m128i *)(src + i + 6));
            _mm_storeu_si128((__m128i *)(dst + i), _mm_add_epi64(_mm_sll_epi64(a, amount), add));
            _mm_storeu_si128((__m128i *)(dst + i + 2), _mm_add_epi64(_mm_sll_epi64(b, amount), add));
            _mm_storeu_si128((__m128i *)(dst + i + 4), _mm_add_epi64(_mm_sll_epi64(c, amount), add));
            _mm_storeu_si128((__m128i *)(dst + i + 6), _mm_add_epi64(_mm_sll_epi64(d, amount), add));
        }
        for (; i + 1 < count; i += 2) {
            __m128i x = _mm_loadu_si128((const __m128i *)(src + i));
            x = _mm_add_epi64(_mm_sll_epi64(x, amount), add);
            _mm_storeu_si128((__m128i *)(dst + i), x);
        }
    }
    __m128i mul = _mm_set1_epi64x((int64_t)factor);
    for (; i + 1 < count; i += 2) {
        __m128i x = _mm_loadu_si128((const __m128i *)(src + i));
        __m128i high = _mm_mul_epu32(_mm_srli_epi64(x, 32), mul);
        high = _mm_add_epi64(high, _mm_mul_epu32(x, _mm_srli_epi64(mul, 32)));
        x = _mm_add_epi64(_mm_mul_epu32(x, mul), _mm_slli_epi64(high, 32));
        _mm_storeu_si128((__m128i *)(dst + i), _mm_add_epi64(x, add));
    }
#elif defined(__aarch64__) && defined(__ARM_NEON)
    uint64x2_t add = vdupq_n_u64(bias);
    if (factor > 1 && !(factor & (factor - 1))) {
        int bits = 0;
        for (uint64_t f = factor; f > 1; f >>= 1) ++bits;
        int64x2_t amount = vdupq_n_s64(bits);
        for (; i + 1 < count; i += 2) {
            uint64x2_t x = vreinterpretq_u64_s64(vld1q_s64(src + i));
            x = vaddq_u64(vshlq_u64(x, amount), add);
            vst1q_s64(dst + i, vreinterpretq_s64_u64(x));
        }
    }
    for (; i + 1 < count; i += 2) {
        uint64x2_t x = vreinterpretq_u64_s64(vld1q_s64(src + i));
        uint32x2_t lo = vmovn_u64(x);
        uint32x2_t hi = vshrn_n_u64(x, 32);
        uint64x2_t cross = vmull_n_u32(hi, (uint32_t)factor);
        cross = vmlal_n_u32(cross, lo, (uint32_t)(factor >> 32));
        x = vaddq_u64(vmull_n_u32(lo, (uint32_t)factor), vshlq_n_u64(cross, 32));
        vst1q_s64(dst + i, vreinterpretq_s64_u64(vaddq_u64(x, add)));
    }
#endif
    for (; i < count; i++) {
        uint64_t result = (uint64_t)src[i] * factor + bias;
        memcpy(dst + i, &result, sizeof result);
    }
}

/* Internal gate for a pinned unary map. Exact alias is safe. Shifted
 * overlaps are handled in memmove order by the ordinary scalar path. */
SCOPE_LOCAL void cfjit_map_affine(const int64_t *src, int64_t *dst, int64_t n,
                                  int64_t multiplier, int64_t bias) {
    scope_affine_rows(src, dst, n, (uint64_t)multiplier, (uint64_t)bias);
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

/* Check the current frame before accessing any host buffer. The entry
 * point is selected at pin time, and the pin cannot expire until the
 * enclosing synchronous callback has returned. */
static inline int scope_check(const struct scope_frame *f, int64_t token, int64_t kind,
                              const void *args, int64_t argc, void *out) {
    if (token <= 0 || token != f->token) return -2;
    if (f->busy) return -6;
    /* Keep the signature validated by cfjit_with_scope intact. Reject
     * oversized arities before packing so they cannot alias another type. */
    if ((uint64_t)argc > 8 || kind < 1 || kind > 2 ||
        ((kind << 8) | argc) != f->signature) return -2;
    if (!out || (argc && !args)) return -1;
    return 0;
}

/* Only exact, checked i64 signatures can carry these plans. The JIT
 * proves the entire live IR block before publishing the coefficients.
 * Keep every operation unsigned, including reversed subtraction. */
static inline void scope_result(int64_t *out, uint64_t value) {
    memcpy(out, &value, sizeof value);
}

static inline uint64_t scope_binary_op(int plan, uint64_t x, uint64_t y) {
#if defined(__APPLE__) && defined(__x86_64__)
    /* Darwin TLV lookup already requires an indirect call. Group the
     * arithmetic and bitwise operations into small select trees so clang
     * need not dispatch a second time through a six-way jump table. */
    if (plan <= 5) return plan == 5 ? x * y : (plan == 3 ? x + y : x - y);
    return plan == 6 ? x & y : (plan == 7 ? x | y : x ^ y);
#else
    uint64_t value;
    switch (plan) {
    case 3: value = x + y; break;
    case 4: value = x - y; break;
    case 5: value = x * y; break;
    case 6: value = x & y; break;
    case 7: value = x | y; break;
    default: value = x ^ y; break; /* tag 8 */
    }
    return value;
#endif
}

static inline uint64_t scope_binary(const struct scope_frame *f, uint64_t x, uint64_t y) {
    return f->multiplier * scope_binary_op(f->plan, x, y) + f->bias;
}

/* Unswitch the proven operation once per span. The scalar path also
 * handles the one-row alias case before any stores can affect its input. */
static inline void scope_binary_rows(const struct scope_frame *f, const int64_t *src,
                                     int64_t *dst, int64_t rows) {
    if (rows == 1) {
        scope_result(dst, scope_binary(f, (uint64_t)src[0], (uint64_t)src[1]));
        return;
    }
    const uint64_t factor = f->multiplier, bias = f->bias;
#define BINARY_ROWS(TAG) case TAG: \
    for (int64_t i = 0; i < rows; ++i) { \
        uint64_t v = scope_binary_op(TAG, (uint64_t)src[2*i], (uint64_t)src[2*i+1]); \
        scope_result(dst + i, factor * v + bias); \
    } \
    break
    switch (f->plan) {
        BINARY_ROWS(3);
        BINARY_ROWS(4);
        BINARY_ROWS(5);
        BINARY_ROWS(6);
        BINARY_ROWS(7);
        BINARY_ROWS(8);
    }
#undef BINARY_ROWS
}

/* Keep the scalar arguments in their native ABI positions. Each gate
 * calls only the address pinned by cfjit_with_scope. No guest pointer
 * or TLS pointer crosses the scope boundary, even on nested callbacks. */
#define SCOPE_DIRECT(NAME, SIG, T, TYPES, ARGS, PARAMS, SPECIALIZE) \
SCOPE_PUBLIC int64_t NAME PARAMS { \
    struct scope_frame *f = &scope_top; \
    if (token <= 0 || token != f->token) return -2; \
    if (f->busy) return -6; \
    if (f->signature != (SIG)) return -2; \
    if (!out) return -1; \
    SPECIALIZE \
    T (*invoke) TYPES = (T (*) TYPES)(uintptr_t)f->address; \
    f->busy = 1; \
    *out = invoke ARGS; \
    f->busy = 0; \
    return 0; \
}

SCOPE_DIRECT(cfjit_direct_i64_0, 256, int64_t, (void), (),
             (int64_t token, int64_t *out),
             if (f->plan) { scope_result(out, f->bias); return 0; })
SCOPE_DIRECT(cfjit_direct_i64_1, 257, int64_t, (int64_t), (a),
             (int64_t token, int64_t a, int64_t *out),
             if (f->plan) { scope_result(out, f->multiplier * (uint64_t)a + f->bias); return 0; })
SCOPE_DIRECT(cfjit_direct_i64_2, 258, int64_t, (int64_t, int64_t), (a, b),
             (int64_t token, int64_t a, int64_t b, int64_t *out),
             if (f->plan) { scope_result(out, scope_binary(f, (uint64_t)a, (uint64_t)b)); return 0; })
SCOPE_DIRECT(cfjit_direct_f64_0, 512, double, (void), (),
             (int64_t token, double *out), (void)0;)
SCOPE_DIRECT(cfjit_direct_f64_1, 513, double, (double), (a),
             (int64_t token, double a, double *out), (void)0;)
SCOPE_DIRECT(cfjit_direct_f64_2, 514, double, (double, double), (a, b),
             (int64_t token, double a, double b, double *out), (void)0;)
#undef SCOPE_DIRECT

/* Keep the public scalar ABI at the TLS boundary. In particular, a
 * one-row call needs neither a batch loop nor span arithmetic. */
SCOPE_PUBLIC int64_t cfjit_scope_i64v(int64_t token, const int64_t *args,
                                      int64_t argc, int64_t *out) {
    struct scope_frame *f = &scope_top;
    int rc = scope_check(f, token, 1, args, argc, out);
    if (rc) return rc;
    if (f->plan) {
        uint64_t value = f->bias;
        if (argc == 1) value += f->multiplier * (uint64_t)args[0];
        if (argc == 2) value = scope_binary(f, (uint64_t)args[0], (uint64_t)args[1]);
        scope_result(out, value);
        return 0;
    }
    f->busy = 1;
    if (argc == 2) {
        typedef int64_t (*binary)(int64_t, int64_t);
        *out = ((binary)(uintptr_t)f->address)(args[0], args[1]);
    } else {
        *out = scope_integer((uintptr_t)f->address, args, argc);
    }
    f->busy = 0;
    return 0;
}

SCOPE_PUBLIC int64_t cfjit_scope_f64v(int64_t token, const double *args,
                                      int64_t argc, double *out) {
    struct scope_frame *f = &scope_top;
    int rc = scope_check(f, token, 2, args, argc, out);
    if (rc) return rc;
    f->busy = 1;
    cfjit_dispatch_f64(f->address, args, argc, out);
    f->busy = 0;
    return 0;
}

/* Select the native prototype once for the entire span. Each invocation
 * still consumes one row, including calls that can change guest state. */
#define SCOPE_ROWS(T, N, PARAMS, ...) do { \
    T (*invoke) PARAMS = (T (*) PARAMS)(uintptr_t)f->address; \
    const T *a = args; \
    T *dst = out; \
    for (int64_t i = 0; i < rows; ++i, a += (N)) dst[i] = invoke(__VA_ARGS__); \
} while (0)

SCOPE_LOCAL int64_t cfjit_scope_apply(int64_t token, int64_t kind, const void *args,
                                     int64_t argc, int64_t rows, void *out) {
    struct scope_frame *f = &scope_top;
    int rc = scope_check(f, token, kind, args, argc, out);
    if (rc) return rc;
    if (rows < 1 || rows > INT64_MAX / 8 ||
        (argc && rows > INT64_MAX / 8 / argc)) return -1;
    if (argc && rows > 1) {
        uintptr_t in = (uintptr_t)args, dst = (uintptr_t)out;
        if (dst >= in ? dst - in < (uintptr_t)rows * argc * 8 :
                        in - dst < (uintptr_t)rows * 8) return -1;
    }
    if (kind == 1 && argc == 2 && f->plan) {
        scope_binary_rows(f, args, out, rows);
        return 0;
    }
    /* Only a checked pure constant reaches this path. No guest code runs,
     * and the scope keeps the originating generation pinned throughout. */
    if (kind == 1 && !argc && f->plan) {
        if (rows == 1) {
            memcpy(out, &f->bias, sizeof f->bias);
            return 0;
        }
        int64_t value;
        memcpy(&value, &f->bias, sizeof value);
        for (int64_t i = 0; i < rows; ++i) ((int64_t *)out)[i] = value;
        return 0;
    }
    /* One exclusive reservation cannot be entered recursively through a
     * guest callback. No registry mutex is held across any guest call. */
    f->busy = 1;
    if (kind == 1 && !argc) {
        /* The scope pins this address across all rows. A zero-argument
         * function can still change state or call back into the host. */
        int64_t (*invoke)(void) = (int64_t (*)(void))(uintptr_t)f->address;
        int64_t *dst = out;
        do {
            *dst++ = invoke();
        } while (--rows);
    } else if (kind == 1 && argc == 1 && rows > 1 && f->plan) {
        scope_affine_rows(args, out, rows, f->multiplier, f->bias);
    } else if (kind == 1) {
        typedef int64_t I;
        switch (argc) {
        case 1: SCOPE_ROWS(I, 1, (I), a[0]); break;
        case 2: SCOPE_ROWS(I, 2, (I,I), a[0],a[1]); break;
        case 3: SCOPE_ROWS(I, 3, (I,I,I), a[0],a[1],a[2]); break;
        case 4: SCOPE_ROWS(I, 4, (I,I,I,I), a[0],a[1],a[2],a[3]); break;
        case 5: SCOPE_ROWS(I, 5, (I,I,I,I,I), a[0],a[1],a[2],a[3],a[4]); break;
        case 6: SCOPE_ROWS(I, 6, (I,I,I,I,I,I), a[0],a[1],a[2],a[3],a[4],a[5]); break;
        case 7: SCOPE_ROWS(I, 7, (I,I,I,I,I,I,I), a[0],a[1],a[2],a[3],a[4],a[5],a[6]); break;
        case 8: SCOPE_ROWS(I, 8, (I,I,I,I,I,I,I,I), a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]); break;
        }
    } else if (!argc) {
        double (*invoke)(void) = (double (*)(void))(uintptr_t)f->address;
        for (int64_t i = 0; i < rows; ++i) ((double *)out)[i] = invoke();
    } else {
        typedef double D;
        switch (argc) {
        case 1: SCOPE_ROWS(D, 1, (D), a[0]); break;
        case 2: SCOPE_ROWS(D, 2, (D,D), a[0],a[1]); break;
        case 3: SCOPE_ROWS(D, 3, (D,D,D), a[0],a[1],a[2]); break;
        case 4: SCOPE_ROWS(D, 4, (D,D,D,D), a[0],a[1],a[2],a[3]); break;
        }
    }
    f->busy = 0;
    return 0;
}
#undef SCOPE_ROWS
#undef SCOPE_LOCAL
#undef SCOPE_PUBLIC
#endif
