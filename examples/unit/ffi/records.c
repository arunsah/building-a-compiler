#include <stdint.h>

// Each execution starts with a fresh copy of this variable.
static uint32_t last = 0;

void record(uint32_t value) {
    last = value;
}

uint32_t recorded(void) {
    return last;
}
