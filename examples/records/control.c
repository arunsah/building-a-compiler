// Built independently of the Ava definitions. Keep the two sides honest
// by checking different values before and after each crossing.
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct { int32_t x, y; } Point;
typedef struct { int8_t flag; uint16_t code; } Stamp;
typedef struct { Stamp stamp; double value; } Reading;
typedef struct { double value; int32_t id; } Reverse;
typedef struct { float x, y; } PackedPair;
typedef struct { float scale; uint32_t tag; } Tagged;
typedef struct { double x, y; } Doubles;
typedef struct { double first, second, third; } Wide;
typedef struct { const uint8_t *data; size_t length; } Link;
typedef struct { uint64_t x, y; } Words;
typedef struct { double x; uint64_t y; } Mixed;

_Static_assert(sizeof(Point) == 8 && offsetof(Point, y) == 4, "Point");
_Static_assert(sizeof(Stamp) == 4 && offsetof(Stamp, code) == 2, "Stamp");
_Static_assert(sizeof(Reading) == 16 && _Alignof(Reading) == 8, "Reading");
_Static_assert(offsetof(Reading, value) == 8, "nested padding");
_Static_assert(sizeof(Wide) == 24 && offsetof(Wide, third) == 16, "Wide");

extern Point shift(Point, int32_t);
extern Reading revise(Reading);
extern PackedPair swap(PackedPair);
extern Tagged mark(Tagged);
extern Reverse invoke(Reverse, Reverse (*)(Reverse));
extern Link follow(Link);
extern Wide cycle(Wide, int32_t);
extern uint64_t integer_pressure(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                 Words, uint64_t, int8_t);
extern Doubles float_pressure(double, double, double, double, double, double, double,
                              Doubles, double, Mixed, uint64_t);

Reading calibrate(Reading r, int32_t delta) {
    assert(r.stamp.flag == -3 && r.stamp.code == 60000 && r.value == 0.25);
    assert(delta == -3);
    return (Reading){{-7, 40001}, r.value + delta};
}

PackedPair flip(PackedPair p, float scale) {
    assert(p.x == -2.0f && p.y == 5.25f && scale == -2.0f);
    return (PackedPair){p.y * scale, -0.5f};
}

static Reverse change(Reverse r) {
    assert(r.value == 0.125 && r.id == -47);
    return (Reverse){17.25, -19};
}

Wide rotate(Wide p, int32_t delta) {
    assert(p.first == 2 && p.second == 3 && p.third == 5 && delta == -4);
    return (Wide){p.third + delta, p.first + delta, p.second + delta};
}

uint64_t sum_words(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e,
                   Words pair, uint64_t tail, int8_t last) {
    assert(a == 2 && b == 3 && c == 4 && d == 5 && e == 1);
    assert(pair.x == 7 && pair.y == 6 && tail == 9 && last == -12);
    return a + b + c + d + e + pair.x + pair.y + tail + 5;
}

Doubles sum_doubles(double a, double b, double c, double d, double e, double f, double g,
                    Doubles pair, double tail, Mixed m, uint64_t last) {
    assert(a == 2 && b == 3 && c == 4 && d == 5 && e == 6 && f == 7 && g == 1);
    assert(pair.x == 9 && pair.y == 8 && tail == 10);
    assert(m.x == 11 && m.y == 12 && last == 14);
    return (Doubles){tail, m.x + last};
}

extern int32_t forward(Wide);
extern double pass_bits(double);
extern uint8_t *guarded(uint8_t *);

int32_t check_wide(int32_t key, Wide data) {
    assert(key == 37 && data.first == 2 && data.second == 3 && data.third == 5);
    return key + (int32_t)data.third;
}

int main(void) {
    assert(forward((Wide){2, 3, 5}) == 42);
    assert(pass_bits(-0.125) == -0.125);
    uint8_t bytes_out[24];
    for (size_t i = 0; i < 24; ++i) bytes_out[i] = 0xaa;
    assert(guarded(bytes_out) == bytes_out);
    for (size_t i = 0; i < 16; ++i) assert(bytes_out[i] == (i + 8) % 16 + 1);
    assert(bytes_out[16] == 42);
    for (size_t i = 17; i < 24; ++i) assert(bytes_out[i] == 0xaa);
    Point p = shift((Point){-2, 44}, 4);
    assert(p.x == 2 && p.y == 40);
    Reading r = revise((Reading){{-3, 60000}, 0.25});
    assert(r.stamp.flag == -7 && r.stamp.code == 40002 && r.value == -2.75);
    PackedPair q = swap((PackedPair){-2.0f, 5.25f});
    assert(q.x == -10.5f && q.y == -0.5f);
    Tagged t = mark((Tagged){1.25f, 41});
    assert(t.scale == 1.25f && t.tag == 42);
    Reverse v = invoke((Reverse){0.125, -47}, change);
    assert(v.value == 17.25 && v.id == -18);
    const uint8_t bytes[] = {40, 2};
    Link l = follow((Link){bytes, 1});
    assert(l.data == bytes && l.length == 2);
    Wide w = cycle((Wide){2, 3, 5}, -4);
    assert(w.first == -2 && w.second == -1 && w.third == 1);
    assert(integer_pressure(1, 2, 3, 4, 5, (Words){6, 7}, 8, -12) == 42);
    Doubles z = float_pressure(1, 2, 3, 4, 5, 6, 7, (Doubles){8, 9}, 10, (Mixed){11, 12}, 13);
    assert(z.x == 25 && z.y == 10);
    puts("C and Ava agree on fields, copies and register pressure.");
}
