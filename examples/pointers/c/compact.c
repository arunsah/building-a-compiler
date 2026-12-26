#include <stddef.h>
#include <stdint.h>

// Same contract as compact in digits.ava. No access for an empty input.
size_t compact(uint8_t *p, size_t count) {
    size_t kept = 0;
    for (size_t i = 0; i < count; ++i) {
        uint8_t byte = p[i];
        if (byte >= 48 && byte <= 57) p[kept++] = byte;
    }
    return kept;
}

#ifdef CHECK_COMPACT
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(compact(NULL, 0) == 0);
    uint8_t selected[] = {99, '4', '+', '2', '9', 88};
    assert(compact(selected + 1, 3) == 2);
    assert(selected[0] == 99 && selected[4] == '9' && selected[5] == 88);
    assert(selected[1] == '4' && selected[2] == '2');
    for (unsigned i = 0; i < 256; ++i) {
        uint8_t bytes[] = {0, (uint8_t)i, 0, '7'};
        size_t n = compact(bytes, 4);
        if (i >= '0' && i <= '9') {
            assert(n == 2 && bytes[0] == i && bytes[1] == '7');
        } else {
            assert(n == 1 && bytes[0] == '7');
        }
    }
    puts("C compact passed null plus zero, a subview with sentinels and all 256 byte values");
}
#endif
