#include <stdint.h>
#include <stdio.h>

typedef struct { int32_t x, y; } Point;
extern Point shift(Point p, int32_t dx);

int main(void) {
    Point p = shift((Point){-2, 44}, 4);
    printf("(%d, %d)\n", (int)p.x, (int)p.y);
    return p.x == 2 && p.y == 40 ? 0 : 1;
}
