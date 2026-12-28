// A shell cannot supply duplicate names or a malformed entry reliably.
// Pass exactly the vector this test means to inspect.
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char *args[] = {"probe", NULL};
    char *entries[] = {"MODE", "=empty", "MODEL=slow", "MODE=fast", "MODE=second",
                       "EMPTY=", "LABEL=a=b", "BAD=A\377", NULL};
    execve(argv[1], args, entries);
    return 3;
}
