#include <stdint.h>

// Both calls share the same four writable bytes, initially 40 in .data.
uint32_t add_external(uint32_t a, uint32_t b) {
    static uint32_t id = 40;
    return ++id;
}
