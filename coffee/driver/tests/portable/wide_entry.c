/* Compile separately from the Coffee callee so the platform C compiler
 * determines argument placement. This is a test client, not an SDK shim. */
#include <stdint.h>
#include <stdio.h>

typedef int64_t word;
extern word wide_nine(word, word, word, word, word, word, word, word, word);
extern word wide_twelve(word, word, word, word, word, word, word, word,
                        const word *, word, word, word *);
extern double wide_mixed(double, word, double, double, double, double,
                         double, double, double, double, word, double);
typedef double (*mixed_callback)(word, double, double, double, double, double,
                                 double, double, double, double, word, double);
extern double wide_callback(mixed_callback, word, word);

double verify_mixed(word tag, double j, double i, double h, double g, double f,
                    double e, double d, double c, double b, word n, double a) {
    if (tag != INT64_C(4294967297) + n || a != (double)n + 0.5 ||
        b != -2.5 || c != 3.5 || d != -4.5 || e != 5.5 || f != -6.5 ||
        g != 7.5 || h != -8.5 || i != 9.5 || j != -(double)n - 10.5)
        return -1.0;
    return a;
}

int main(void) {
    for (word n = 1; n <= 32; ++n) {
        word input = INT64_C(4294967297) + n;
        word output[] = {13, -1, 37};
        word j = -INT64_C(8589934593) + n;
        word k = INT64_C(17179869185) - n;
        word expected = n - 4 + 9 - 16 + 25 - 36 + 49 - 64 + 9 * input;
        if (wide_nine(n, -2, 3, -4, 5, -6, 7, -8, input) != expected)
            return 1;
        if (wide_twelve(n, -2, 3, -4, 5, -6, 7, -8, &input, j, k,
                        &output[1]) != expected)
            return 2;
        if (output[1] != expected + 10 * j + 11 * k ||
            output[0] != 13 || output[2] != 37 || input != INT64_C(4294967297) + n)
            return 3;
        if (wide_mixed((double)n + 0.5, n, -2.5, 3.5, -4.5, 5.5, -6.5,
                       7.5, -8.5, 9.5, input, -(double)n - 10.5) != (double)n + 0.75)
            return 4;
        if (wide_callback(verify_mixed, n, input) != (double)n + 0.75)
            return 5;
    }
    puts("PASS native C caller and Coffee 9/12-word entries");
    return 0;
}
