#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
static int32_t identity(int32_t x) { return x; }
static unsigned calls;

Operation get_operation(void) {
    // The second acquisition fails even when its result is discarded.
    return ++calls == 1 ? identity : 0;
}
