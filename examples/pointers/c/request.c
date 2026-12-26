#include <stddef.h>
#include <stdint.h>

struct Request {
    uint8_t flags;
    size_t bytes;
    size_t alignment;
};

_Static_assert(sizeof(struct Request) == 24, "size");
_Static_assert(_Alignof(struct Request) == 8, "alignment");
_Static_assert(offsetof(struct Request, flags) == 0, "flags");
_Static_assert(offsetof(struct Request, bytes) == 8, "bytes");
_Static_assert(offsetof(struct Request, alignment) == 16, "alignment");

_Alignas(32) static uint8_t data[96] = { [0] = 19, [95] = 23 };

int32_t sample(const struct Request *request, void **out) {
    if (request->flags != 0 || request->bytes != sizeof data ||
        request->alignment != 32) return 1;
    *out = data;
    return 0;
}
