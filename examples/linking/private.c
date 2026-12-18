#include <stdint.h>

// Keep this unused function in the object so we can inspect its binding.
// Its name matches the reference in helper.o, but its binding is local.
static __attribute__((used)) uint32_t adjust(uint32_t x) {
    return x - 1;
}
