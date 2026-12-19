#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int32_t (*Operation)(int32_t);
extern int32_t accept(Operation op);

static int32_t identity(int32_t x) { return x; }
static void cleanup(void) { fputs("cleanup\n", stderr); }

int main(int argc, char **argv) {
    (void)argv;
    if (atexit(cleanup) != 0) return 90;
    // Any extra argument deliberately violates the required callback contract.
    fprintf(stderr, "result = %d\n", accept(argc == 1 ? identity : 0));
    fputs("host continued\n", stderr);
    return 0;
}
