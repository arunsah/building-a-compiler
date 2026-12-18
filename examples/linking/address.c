#include <stdint.h>

extern uint32_t read_at(const uint32_t *values, uint32_t index);

// Only the two C functions exchange a pointer. Compile read.c separately.
uint32_t add_external(uint32_t a, uint32_t b) {
    static const uint32_t table[] = {5, 21, 2, 77};
    return a + read_at(table, b & 3);
}
