#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
extern int32_t accept(int32_t, int32_t, int32_t, int32_t, Operation, Operation);

static int32_t identity(int32_t x) { return x; }
int32_t drive(void) {
    // Replace either identity with 0 to identify the failing parameter.
    return accept(1, 20, 3, 18, identity, identity);
}
