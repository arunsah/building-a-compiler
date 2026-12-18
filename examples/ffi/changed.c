#include <stdint.h>

// Link this in place of arithmetic.o. The same Ava caller now returns 43.
uint32_t add_external(uint32_t left, uint32_t right) {
    return left + right + 1;
}
