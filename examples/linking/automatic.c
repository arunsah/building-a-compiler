#include <stdint.h>

// Compare with data.c. Each call starts with a fresh id and returns 41.
uint32_t add_external(uint32_t a, uint32_t b) {
    uint32_t id = 40;
    return ++id;
}
