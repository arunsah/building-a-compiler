#include <stddef.h>
#include <stdint.h>
const uint8_t *first_digit(const uint8_t *p, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (p[i] >= 48 && p[i] <= 57) return p + i;
    }
    return NULL;
}
