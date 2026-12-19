#include <stdint.h>
#include <string.h>

extern int64_t calculate(int64_t n);
extern int64_t again(int64_t n);

// Keep the bridge visible so we can compare a call with a tail jump.
__attribute__((noinline))
int64_t bridge(int64_t n) {
    return calculate(n);
}

int main(int argc, char **argv) {
    if (argc == 1) return (int)calculate(2);
    if (strcmp(argv[1], "direct") == 0) return (int)calculate(0);
    return (int)again(0);
}
