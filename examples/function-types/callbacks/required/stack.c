#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
extern Operation get_operation(void);
extern int32_t accept(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, Operation);

int32_t drive(void) {
    // The six integers use all six argument registers.
    return accept(1, 2, 3, 4, 5, 6, get_operation());
}
