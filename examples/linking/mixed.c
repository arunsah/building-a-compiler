#include <stdint.h>

uint32_t id = 40; // .data supplies the initial value.
uint32_t calls;   // .bss reserves space for a zero-initialised counter.

uint32_t add_external(uint32_t a, uint32_t b) {
    // Postfix increment uses the old values. The sums are 40 + 0 and 41 + 1.
    return id++ + calls++;
}
