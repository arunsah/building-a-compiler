#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
extern Operation get_operation(void);

// Ava passes a private entry point. C passes a callback back into Ava.
int32_t drive(int32_t (*accept)(Operation)) {
    return accept(get_operation());
}
