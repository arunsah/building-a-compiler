// Linux x86-64. Run one compiled version per process. Compare outputs
// before timing, then report every batch so slow samples remain visible.
#define _POSIX_C_SOURCE 200809L
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

extern int32_t uses(int32_t);
extern int32_t predict(int32_t);
extern int32_t packed(int32_t);

typedef int32_t (*Work)(int32_t);

static uint64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) exit(1);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}

static int64_t batch(Work work, int count) {
    int64_t total = 0;
    for (int i = 0; i < count; ++i) total += work(i & 15);
    return total;
}

int main(void) {
    enum { cycles = 65536, count = cycles * 16 };
    Work tasks[] = {uses, predict, packed};
    const char *names[] = {"graph", "model", "compact"};
    for (int x = 0; x < 16; x++) {
        if (uses(x) != 51 - x || predict(x) != 7 * x - 7 || packed(x) != predict(x))
            return 1;
    }
    for (int i = 0; i < 3; ++i) {
        int64_t expected = (i ? 728 : 696);
        if (batch(tasks[i], 16 * 1024) != 1024 * expected) return 1;
        for (int trial = 0; trial < 9; ++trial) {
            uint64_t start = now();
            int64_t total = batch(tasks[i], count);
            uint64_t end = now();
            if (total != cycles * expected || end <= start) return 1;
            printf("%s %d %d %" PRIu64 " %" PRId64 "\n",
                   names[i], trial, count, end - start, total);
        }
    }
    return 0;
}
