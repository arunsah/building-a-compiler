#include <stdint.h>
#include <stdio.h>

extern int32_t calculate(int32_t x);

unsigned calls;
int32_t last_value;

int main(void) {
    int32_t result = calculate(19);
    printf("calls = %u, last value = %d, result = %d\n",
           calls, last_value, result);
    return 0;
}
