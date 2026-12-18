#include <stdint.h>

// Compile again with -DCAPACITY=64 and compare the writable load sizes.
#ifndef CAPACITY
#define CAPACITY 1048576
#endif

uint32_t add_external(uint32_t a, uint32_t b) {
    static unsigned char seen[CAPACITY];
    // Our caller visits indices 19 and 21. Each starts at zero.
    return a + b + seen[a % CAPACITY]++;
}
