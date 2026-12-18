#include <stdint.h>

// Keep this object small so we can follow a single call from ffi/main.ava.
uint32_t add_external(uint32_t left, uint32_t right) {
    return left + right;
}
