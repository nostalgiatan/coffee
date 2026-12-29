/* Compile separately from the Coffee callee so the platform C compiler
 * determines argument placement. This is a test client, not an SDK shim. */
#include <stdint.h>
#include <stdio.h>

typedef int64_t word;
extern word wide_nine(word, word, word, word, word, word, word, word, word);
extern word wide_twelve(word, word, word, word, word, word, word, word,
                        const word *, word, word, word *);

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
    }
    puts("PASS native C caller and Coffee 9/12-word entries");
    return 0;
}
