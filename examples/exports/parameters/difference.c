#include <stdint.h>
#include <stdio.h>

extern int32_t difference(int32_t a, int32_t b);

int main(void) {
    printf("%d\n", difference(10, 3));
    return 0;
}
