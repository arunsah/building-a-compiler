#include <stdint.h>
#include <stdio.h>

typedef struct { double x, y; } Doubles;
typedef struct { int32_t x, y; } Pair;
extern Doubles swap_doubles(Doubles p);
extern Pair return_pair(Pair p);

Pair adjust(Pair p, int32_t dx) {
    if (p.x != -2 || p.y != 44 || dx != 4) return (Pair){0, 0};
    return (Pair){p.x + dx, p.y - dx};
}

int main(void) {
    Doubles d = swap_doubles((Doubles){-2.5, 44.25});
    Pair p = return_pair((Pair){-2, 44});
    if (d.x != 44.25 || d.y != -2.5) return 1;
    if (p.x != 40 || p.y != 2) return 2;
    puts("Doubles and Pair passed");
    return 0;
}
