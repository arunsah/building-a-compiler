#include <stdint.h>

typedef int32_t (*Operation)(int32_t);
typedef _Bool (*Predicate)(int32_t);
typedef void (*Visitor)(int32_t);
typedef int8_t (*Narrow)(int8_t);

Operation relay(Operation op) {
    return op;
}

static int32_t plus_two(int32_t x) { return x + 2; }
Operation get_operation(void) { return plus_two; }

int32_t check_both(Predicate test) {
    return test(21) && !test(-21) ? 42 : 1;
}

int32_t adjust(Narrow op) { return -(int32_t)op(-40); }

static uint32_t total;
static unsigned calls;
void record(int32_t value) {
    ++calls;
    total += (uint32_t)value;
}

int32_t visit_twice(Visitor visit) {
    visit(17);
    visit(25);
    return calls == 2 && total == 42 ? 42 : 1;
}

static unsigned ticks;
void record_one(void) { ++ticks; }
int32_t visit_once(void (*op)(void)) {
    op();
    return ticks == 1 ? 42 : 1;
}
