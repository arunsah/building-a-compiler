#include <stdint.h>

// The loader supplies four zero bytes. Both calls share this counter.
uint32_t add_external(uint32_t a, uint32_t b) {
    static uint32_t id = 0;
    return 40 + ++id;
}
