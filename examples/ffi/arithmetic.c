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

uint32_t subtract(uint32_t left, uint32_t right) {
    return left - right;
}

uint8_t pop_count(uint8_t value) {
    uint8_t count = 0;
    while (value != 0) {
        count += value & 1;
        value >>= 1;
    }
    return count;
}

uint32_t combine(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return a + b * 2 + c * 3 + d * 4;
}
