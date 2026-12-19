#include <stdint.h>

typedef int32_t (*Operation)(int32_t);

static int32_t identity(int32_t x) { return x; }

Operation get_operation(void) {
    return identity;
}
