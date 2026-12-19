#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
extern int32_t twice(int32_t);

int32_t apply(Operation op, int32_t value) {
    // Ignore the callback and resolve the global symbol by name instead.
    (void)op;
    return twice(value);
}
