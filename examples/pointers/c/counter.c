#include <stdint.h>

struct Counter {
#ifdef TRACK_CALLS
    uint32_t calls;
#endif
    uint32_t value;
};

static struct Counter state = { .value = 19 };

struct Counter *counter(void) {
    return &state;
}

uint32_t add(struct Counter *p, uint32_t amount) {
#ifdef TRACK_CALLS
    p->calls++;
#endif
    p->value += amount;
    return p->value;
}
