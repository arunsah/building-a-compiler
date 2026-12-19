#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

extern int64_t widen(int8_t x);
extern int32_t flag(bool x);
extern uint64_t seventh(int32_t a, int32_t b, int32_t c, int32_t d,
                        int32_t e, int32_t f, uint8_t g);

int main(void) {
    // An exit status would hide the upper bits of both wide results.
    printf("widen(-3) = %lld\n", (long long)widen(-3));
    printf("flag(false) = %d\n", flag(false));
    printf("seventh = %llu\n",
           (unsigned long long)seventh(1, 2, 3, 4, 5, 6, 38));
    return 0;
}
