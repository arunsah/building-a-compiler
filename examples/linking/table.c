#include <stdint.h>

// Compare .rodata at -O0 with the constant section chosen at -O2.
uint32_t add_external(uint32_t a, uint32_t b) {
    static const uint32_t table[] = {5, 21, 2, 77};
    // The low two bits select one of the four entries.
    return a + table[b & 3];
}
