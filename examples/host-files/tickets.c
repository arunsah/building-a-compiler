// A slot can be reused. A ticket cannot be used after close.
#define main cli
#include "../../ava.c"
#undef main

static void application(ProgramHost *host, char *path, int expected) {
    Compilation c = {.host = host, .bench_batch = -1, .bench_warmup = -1, .bench_samples = -1};
    char *args[] = {"./ava", "run", "examples/host-files/words.ava", "--lib-root", "lib",
                    "--", path, NULL};
    int count = 7;
    assert(read_options(&c, &count, args));
    assert(dispatch(&c, count, args) == expected);
    free_compilation(&c);
    assert(!host->files.files && !host->files.count && !host->stopped);
}

int main(void) {
    ProgramHost host = {.filesystem = true};
    application(&host, "/dev/null", 0);
    application(&host, "/dev/null", 0);
    FileTable files = {0};
    int32_t a = (int32_t)host_open(&files, AT_FDCWD, "README.md", 0);
    assert(a >= 3 && close_guest_file(guest_file(&files, a)) == 0);
    int32_t b = (int32_t)host_open(&files, AT_FDCWD, "README.md", 0);
    assert(b > a && files.count == 1 && !guest_file(&files, a));
    assert(close_guest_file(guest_file(&files, a)) == -9);
    assert(guest_file(&files, b));
    int fd = guest_file(&files, b)->fd;
    finish_files(&files);
    assert(fcntl(fd, F_GETFD) == -1 && errno == EBADF);
    assert(!files.files && !files.count);
    // Simulate exhaustion without actually opening 4096 descriptors.
    char root[] = "/tmp/ava-tickets-XXXXXX";
    assert(mkdtemp(root));
    int dir = open(root, O_RDONLY | O_DIRECTORY);
    assert(dir >= 0);
    int seed = openat(dir, "existing", O_CREAT | O_EXCL | O_WRONLY, 0600);
    assert(seed >= 0 && write(seed, "old", 3) == 3 && !close(seed));
    FileTable full = {.files = calloc(4096, sizeof(GuestFile)), .count = 4096};
    assert(full.files);
    for (size_t i = 0; i < full.count; i++) full.files[i].ticket = (int32_t)i + 3;
    assert(host_open(&full, dir, "existing", 577) == -24);
    assert(host_open(&full, dir, "new", 193) == -24);
    struct stat st;
    assert(!fstatat(dir, "existing", &st, 0) && st.st_size == 3);
    assert(fstatat(dir, "new", &st, 0) == -1 && errno == ENOENT);
    free(full.files);
    assert(!unlinkat(dir, "existing", 0) && !close(dir) && !rmdir(root));
    return 0;
}
