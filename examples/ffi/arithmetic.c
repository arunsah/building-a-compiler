#include <stdint.h>

uint32_t add_external(uint32_t left, uint32_t right) {
    return left + right;
}

uint32_t multiply(uint32_t value, uint32_t scale) {
    return value * scale;
}

int32_t answer(void) {
    return 42;
}

_Bool odd(uint32_t value) {
    return value & 1;
}
