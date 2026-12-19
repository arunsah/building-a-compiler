#include <stdint.h>

typedef int32_t (*Operation)(int32_t);

int32_t apply(Operation op, int32_t value) {
    return op(value);
}
