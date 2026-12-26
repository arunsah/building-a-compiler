#include <stdint.h>
#include <stdio.h>
extern void increment(uint8_t *);
int main(void) {
    uint8_t value = 41;
    increment(&value);
    printf("C -> Ava = %u\n", (unsigned)value);
    return value != 42;
}
