#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <time.h>

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    const char *mode = argv[1];
    if (!strcmp(mode, "args")) {
        if (argc != 6 || strcmp(argv[2], "four numbers.ava") || *argv[3] ||
            strcmp(argv[4], "λ") || strcmp(argv[5], "--")) return 9;
        fputs("answer", stdout);
        fputs("note", stderr);
        return 42;
    }
    if (!strcmp(mode, "env")) return getenv("AVA_CHILD_TEST") ? 42 : 1;
    if (!strcmp(mode, "file")) {
        FILE *f = fopen("relative", "rb");
        if (!f) return 1;
        int c = getc(f);
        fclose(f);
        return c;
    }
    if (!strcmp(mode, "timeout")) { sleep(3); return 1; }
    if (!strcmp(mode, "quiet")) { close(1); close(2); sleep(3); return 1; }
    if (!strcmp(mode, "127")) return 127;
    if (!strcmp(mode, "signal")) { raise(SIGTERM); return 99; }
    if (!strcmp(mode, "binary")) { putchar(0); putchar(255); return 0; }
    if (!strcmp(mode, "traffic")) {
        char data[4096];
        memset(data, 'x', sizeof data);
        for (int i = 0; i < 32; ++i) {
            if (fwrite(data, 1, sizeof data, stderr) != sizeof data) return 2;
            if (fwrite(data, 1, sizeof data, stdout) != sizeof data) return 3;
        }
        fflush(stdout);
        size_t n = 0;
        while (getchar() != EOF) ++n;
        return n == 262144 ? 42 : 4;
    }
    if (!strcmp(mode, "read")) {
        int c;
        while ((c = getchar()) != EOF) putchar(c);
        return 0;
    }
    return 0;
}
