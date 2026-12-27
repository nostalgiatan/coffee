/* Same signed integer operations and input domain as work.cf. Kept in
 * a separate translation unit without LTO so the host cannot fold calls. */
#include <stdint.h>

int64_t clang_mix(int64_t x) {
    int64_t y = (x * 1103515245 + 12345) & 2147483647;
    y ^= y >> 11;
    return (y * 1664525 + 1013904223) & 2147483647;
}

int64_t clang_filter(int64_t keys, int64_t values, int64_t n) {
    const int64_t *k = (const int64_t *)(intptr_t)keys;
    const int64_t *v = (const int64_t *)(intptr_t)values;
    int64_t total = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (k[i] >= 8192 && k[i] < 32768) total += v[i];
    }
    return total;
}

int64_t clang_branch(int64_t keys, int64_t values, int64_t n) {
    const int64_t *k = (const int64_t *)(intptr_t)keys;
    const int64_t *v = (const int64_t *)(intptr_t)values;
    int64_t score = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (k[i] < 16384) score += v[i] * 3;
        else if (k[i] < 49152) score -= v[i];
        else score += v[i] >> 2;
    }
    return score;
}
