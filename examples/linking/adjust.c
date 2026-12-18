#include <stdint.h>

// This file's local undoes the increment in helper.c.
static __attribute__((noinline)) uint32_t local(uint32_t x) {
    return x - 1;
}

uint32_t adjust(uint32_t x) {
    return local(x);
}
