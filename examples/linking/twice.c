#include <stdint.h>

extern uint32_t adjust(uint32_t x);

uint32_t add_external(uint32_t a, uint32_t b) {
    // adjust.c subtracts one. Both calls can share a single GOT slot.
    return adjust(a + 1) + adjust(b + 1);
}
