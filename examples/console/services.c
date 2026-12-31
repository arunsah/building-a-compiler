// Build this test alone. The test embeds the driver to supply fresh hosts.
#define main command_line
#include "../../ava.c"
#undef main

typedef struct {
    const char *input;
    size_t quota;
    int first;
    unsigned calls;
    size_t used;
    unsigned char output[64];
} Script;

static int64_t scripted(void *context, bool input, int32_t fd,
                        unsigned char *bytes, size_t count) {
    Script *script = context;
    assert(count && fd == (input ? 0 : 1));
    if (!script->calls++ && script->first) return script->first;
    if (count > script->quota) count = script->quota;
    if (input) {
        size_t remaining = strlen(script->input);
        if (count > remaining) count = remaining;
        memcpy(bytes, script->input, count);
        script->input += count;
    } else {
        assert(count <= sizeof script->output - script->used);
        memcpy(script->output + script->used, bytes, count);
        script->used += count;
    }
    return (int64_t)count;
}

static void exercise(const char *source, Script script, int status, bool stopped,
                     unsigned calls, const char *output, bool available) {
    ProgramHost host = {.context = &script, .transfer = available ? scripted : NULL};
    Compilation c = {.host = &host, .bench_batch = -1, .bench_warmup = -1, .bench_samples = -1};
    char *args[] = {"./ava", "run", (char *)source, "--lib-root", "lib", NULL};
    int count = 5;
    assert(read_options(&c, &count, args));
    int code = dispatch(&c, count, args);
    free_compilation(&c);
    assert(code == status && host.stopped == stopped);
    assert(script.calls == calls && script.used == strlen(output));
    assert(!memcmp(script.output, output, script.used));
    if (stopped) {
        Compilation next = {.host = &host, .bench_batch = -1, .bench_warmup = -1, .bench_samples = -1};
        char *again[] = {"./ava", "run", "examples/execution/wide.ava", "--lib-root", "lib", NULL};
        count = 5;
        assert(read_options(&next, &count, again));
        assert(dispatch(&next, count, again) == 42);
        assert(!host.stopped && !host.status);
        free_compilation(&next);
    }
}

int main(void) {
    const char *hello = "examples/console/hello.ava";
    exercise(hello, (Script){.quota = 3}, 0, false, 5, "Hello, World!\n", true);
    exercise(hello, (Script){.quota = 0}, 1, true, 1, "", true);
    exercise(hello, (Script){.quota = 1, .first = -4}, 0, false, 15, "Hello, World!\n", true);
    exercise(hello, (Script){.quota = 3, .first = -11}, 1, true, 1, "", true);
    exercise(hello, (Script){.quota = 3, .first = 15}, 1, false, 1, "", true);
    exercise(hello, (Script){0}, 1, false, 0, "", false);
    exercise("examples/console/double.ava", (Script){.input = "21\n", .quota = 1},
             0, false, 6, "42\n", true);
    exercise("examples/console/lines.ava", (Script){.input = "2 café\n", .quota = 1},
             0, false, 16, "2 café\n", true);
    exercise("examples/console/window.ava", (Script){.input = "42", .quota = 2},
             0, false, 2, "42", true);
    puts("PASS nine independent hosts and guest completion");
}
