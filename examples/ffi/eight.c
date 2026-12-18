#include <stdint.h>

int32_t calculate(
    int32_t a, int32_t b, int32_t c, int32_t d,
    int32_t e, int32_t f, int32_t g, int32_t h
) {
    // Only the two stack arguments contribute to this calculation.
    (void)a; (void)b; (void)c;
    (void)d; (void)e; (void)f;
    return g * 10 + h;
}
