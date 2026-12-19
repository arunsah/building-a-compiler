#include <stdint.h>

typedef int32_t (*Operation)(int32_t);

// This API uses null to report that no operation was configured.
static Operation find_operation(void) {
    return 0;
}

static int32_t fallback(int32_t x) {
    (void)x;
    return 7;
}

// Ava expects a callable address on every successful return.
Operation get_operation(void) {
    Operation op = find_operation();
    return op ? op : fallback;
}
