#include <stdint.h>

static uint32_t id = 40;
uint32_t *slot = &id;

// The instruction locates slot. The pointer stored there locates id.
uint32_t add_external(uint32_t a, uint32_t b) {
    return ++*slot;
}
