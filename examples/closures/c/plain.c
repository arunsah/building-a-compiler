#include <stdint.h>
int32_t apply(int32_t (*step)(int32_t), int32_t x) { return step(x); }
