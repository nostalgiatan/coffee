#include <stdint.h>
#include <stdio.h>

extern int64_t score(int64_t, int64_t);
extern int64_t coffee_clock_env(void);

int main(void) {
    if (score(6, 35) != 42 || score(-1, -2) != -1 ||
        score(7, INT64_C(4294967297)) != INT64_C(4294967310))
        return 100;
    int rc = (int)coffee_clock_env();
    printf("Coffee cross-object calls passed, clock and environment returned %d\n", rc);
    return rc;
}
