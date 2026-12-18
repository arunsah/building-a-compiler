#include <stdint.h>

uint32_t previous = 40;

// The second call reads the value stored by the first.
// Inspect the displacement and the immediate in the store instruction.
uint32_t add_external(uint32_t a, uint32_t b) {
    uint32_t result = previous;
    previous = 42;
    return result;
}
