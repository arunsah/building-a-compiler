#include <stdint.h>

// The caller owns both variables.
extern unsigned calls;
extern int32_t last_value;

void record(int32_t value) {
    calls++;
    last_value = value;
}
