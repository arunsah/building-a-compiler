#include <stdint.h>
void visit(uint8_t *p, void (*op)(uint8_t *)) {
    op(p);
}
