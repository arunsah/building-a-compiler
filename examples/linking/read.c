#include <stdint.h>

// The caller in address.c limits the index to the four entries in its table.
uint32_t read_at(const uint32_t *values, uint32_t index) {
    return values[index];
}
