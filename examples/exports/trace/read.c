#include <stdint.h>

extern int64_t calculate(void);

// Returning zero makes the division fail after read_value has returned.
int64_t read_value(void) {
    return 0;
}

int main(void) {
    return (int)calculate();
}
