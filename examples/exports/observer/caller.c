#include <stdint.h>
#include <stdio.h>

extern void notify(void);

// The host defines both variables. They start at zero.
unsigned calls;
int32_t last_value;

int main(void) {
    notify();
    printf("calls = %u, last value = %d\n", calls, last_value);
    return 0;
}
