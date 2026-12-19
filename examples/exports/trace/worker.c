#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern int64_t calculate(int64_t n);

// sample.o also contains again, which calls bridge.
int64_t bridge(int64_t n) {
    return calculate(n);
}

static void cleanup(void) {
    fputs("cleanup\n", stderr);
}

static void *worker(void *unused) {
    (void)unused;
    calculate(0);
    fputs("worker returned\n", stderr);
    return NULL;
}

int main(void) {
    pthread_t thread;

    if (atexit(cleanup) != 0) return 90;
    if (pthread_create(&thread, NULL, worker, NULL) != 0) return 91;
    if (pthread_join(thread, NULL) != 0) return 92;

    fputs("host continued\n", stderr);
    return 0;
}
