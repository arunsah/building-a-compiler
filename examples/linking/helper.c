#include <stdint.h>

extern uint32_t adjust(uint32_t x);

// Keep the call visible in the disassembly. Only this file can use this local.
static __attribute__((noinline)) uint32_t local(uint32_t x) {
    return x + 1;
}

uint32_t add_external(uint32_t a, uint32_t b) {
    return adjust(local(a + b));
}
