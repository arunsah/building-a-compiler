#include <stdint.h>

// The loader supplies the initial zero in .bss. The linker fills slot in .data.
static uint32_t id;
uint32_t *slot = &id;

uint32_t add_external(uint32_t a, uint32_t b) {
    return 40 + ++*slot;
}
