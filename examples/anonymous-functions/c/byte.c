#include <stdint.h>

int32_t apply_byte(int32_t (*op)(int8_t)) {
    return op(-2);
}
