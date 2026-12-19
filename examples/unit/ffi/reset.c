#include <stdint.h>

void record(uint32_t value);

void reset(void) {
    record(0);
}
