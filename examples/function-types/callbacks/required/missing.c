#include <stdint.h>

typedef int32_t (*Operation)(int32_t);

Operation get_operation(void) {
    // Deliberately break the promise made by the Ava declaration.
    return 0;
}
