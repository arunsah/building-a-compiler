#include <stdint.h>
int32_t twice(uint8_t *p, int32_t (*step)(uint8_t *, int32_t)) {
    int32_t first = step(p, 1);
    int32_t second = step(p, 1);
    return first == 41 ? second : 0;
}
