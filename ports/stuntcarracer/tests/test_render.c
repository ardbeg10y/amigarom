#include "scr_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL render line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static unsigned reference_pixel(const uint8_t *b, unsigned x, unsigned y) {
    unsigned color = 0, p;
    for (p = 0; p < 4; ++p) {
        unsigned bit = ((unsigned)b[p * 8000u + y * 40u + x / 8u] >> (7u - x % 8u)) & 1u;
        color |= bit << p;
    }
    return color;
}
static void put16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8); p[1] = (uint8_t)value;
}
static void test_pixels_and_spans(void) {
    uint8_t *buffer = malloc(SCR_PLANAR_SIZE);
    unsigned color, begin, end, x, y;
    CHECK(buffer);
    for (color = 0; color < 16; ++color) {
        memset(buffer, 0x5a, SCR_PLANAR_SIZE);
        CHECK(scr_render_pixel(buffer, SCR_PLANAR_SIZE, 319, 199, color) == SCR_OK);
        CHECK(reference_pixel(buffer, 319, 199) == color);
        CHECK(reference_pixel(buffer, 318, 199) == 15);
        CHECK(scr_render_pixel(buffer, SCR_PLANAR_SIZE, 320, 199, color) == SCR_BAD_ARGUMENT);
        for (begin = 0; begin < 320; begin += 7) {
            end = begin + 37u < 320u ? begin + 37u : 320u;
            memset(buffer, 0, SCR_PLANAR_SIZE);
            CHECK(scr_render_span(buffer, SCR_PLANAR_SIZE, begin, end, 11, color) == SCR_OK);
            for (x = 0; x < 320; ++x) {
                CHECK(reference_pixel(buffer, x, 11) == (x >= begin && x < end ? color : 0));
                CHECK(reference_pixel(buffer, x, 10) == 0);
            }
        }
    }
    memset(buffer, 0xff, SCR_PLANAR_SIZE);
    for (y = 0; y < 200; ++y)
        CHECK(scr_render_span(buffer, SCR_PLANAR_SIZE, 0, 320, y, 0) == SCR_OK);
    for (x = 0; x < SCR_PLANAR_SIZE; ++x) CHECK(buffer[x] == 0);
    CHECK(scr_render_span(buffer, SCR_PLANAR_SIZE, 320, 320, 199, 15) == SCR_OK);
    CHECK(scr_render_span(buffer, SCR_PLANAR_SIZE, 2, 1, 0, 0) == SCR_BAD_ARGUMENT);
    free(buffer);
}

static void test_masked_objects(void) {
    uint8_t *buffer = malloc(SCR_PLANAR_SIZE), *expected = malloc(SCR_PLANAR_SIZE);
    uint8_t source[60];
    unsigned row, word, plane, byte, i;
    CHECK(buffer && expected);
    for (i = 0; i < SCR_PLANAR_SIZE; ++i) buffer[i] = (uint8_t)(i * 31u + i / 37u);
    memcpy(expected, buffer, SCR_PLANAR_SIZE);
    for (i = 0; i < sizeof(source); ++i) source[i] = (uint8_t)(i * 37u + 9u);
    /* Deliberately set color bits outside the cleared mask too: source uses
     * (old & mask) | color, not old ^ color and not a clipped source color.
     */
    for (row = 0; row < 3; ++row) for (word = 0; word < 2; ++word)
        for (plane = 0; plane < 4; ++plane) for (byte = 0; byte < 2; ++byte) {
            unsigned src = (row * 2u + word) * 10u;
            unsigned dst = plane * 8000u + (197u + row) * 40u + (18u + word) * 2u + byte;
            expected[dst] = (uint8_t)((expected[dst] & source[src + byte]) |
                                      source[src + 2u + plane * 2u + byte]);
        }
    CHECK(scr_render_masked_object(buffer, SCR_PLANAR_SIZE, 18, 197, 2, 3, source, sizeof(source)) == SCR_OK);
    CHECK(!memcmp(buffer, expected, SCR_PLANAR_SIZE));
    CHECK(scr_render_masked_object(buffer, SCR_PLANAR_SIZE, 18, 197, 2, 3, source, 59) == SCR_TRUNCATED);
    CHECK(!memcmp(buffer, expected, SCR_PLANAR_SIZE));
    CHECK(scr_render_masked_object(buffer, SCR_PLANAR_SIZE, 19, 197, 2, 3, source, 60) == SCR_BAD_ARGUMENT);
    free(expected); free(buffer);
}

static int64_t signed_word(uint16_t bits) {
    return bits < 32768u ? bits : (int64_t)bits - 65536;
}
static int64_t floor_shift(int64_t value, unsigned n) {
    int64_t d = INT64_C(1) << n;
    return value >= 0 ? value / d : -((-value + d - 1) / d);
}
static uint16_t reference_q15(uint16_t a, uint16_t b) {
    return (uint16_t)(uint64_t)floor_shift(signed_word(a) * signed_word(b), 15);
}
static void test_rotation(void) {
    unsigned i;
    uint32_t seed = 7;
    static const uint16_t edge[] = {0, 1, 3, 0x7fff, 0x8000, 0xffff, 0x4000, 0xc000};
    for (i = 0; i < 10000; ++i) {
        uint16_t x, y, sine, cosine, ox, oy, a, b, ex, ey;
        seed = seed * UINT32_C(1664525) + UINT32_C(1013904223); x = (uint16_t)seed;
        seed = seed * UINT32_C(1664525) + UINT32_C(1013904223); y = (uint16_t)(seed >> 16);
        sine = edge[i % 8u]; cosine = edge[(i / 8u) % 8u];
        a = (uint16_t)((uint32_t)reference_q15(cosine, x) + reference_q15(sine, y));
        b = (uint16_t)((uint32_t)reference_q15(cosine, y) - reference_q15(sine, x));
        ex = (uint16_t)(uint64_t)(floor_shift(signed_word(a), 2) + 128);
        ey = (uint16_t)(uint64_t)(floor_shift(signed_word(b), 2) + 64);
        CHECK(scr_render_rotate_vertex(x, y, sine, cosine, &ox, &oy) == SCR_OK);
        CHECK(ox == ex && oy == ey);
    }
}

static void test_angle_tables(void) {
    uint8_t reciprocal[4096], magnitude[4096];
    static const int32_t inputs[] = {0, 1, -1, 3, -3, 255, -255, 20000, -20000, 32767, -32767};
    unsigned i, j;
    uint16_t angle, length;
    for (i = 0; i < 2048; ++i) {
        put16(reciprocal + i * 2u, (uint16_t)i);
        put16(magnitude + i * 2u, 0x8000u);
    }
    for (i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
        for (j = 0; j < sizeof(inputs) / sizeof(inputs[0]); ++j) {
            int32_t x = inputs[i], y = inputs[j];
            uint32_t ax = (uint32_t)(x < 0 ? -x : x), ay = (uint32_t)(y < 0 ? -y : y);
            uint32_t small = ax < ay ? ax : ay, large = ax < ay ? ay : ax;
            int32_t result;
            uint32_t ratio = ax == ay ? 65535u : (small * 65536u) / large;
            if (ax == ay) result = 8192;
            else result = (int32_t)(ratio / 32u);
            if (ax > ay) {
                if ((x < 0) == (y < 0)) result = -result;
                result += x < 0 ? 49152 : 16384;
            } else {
                if ((x < 0) != (y < 0)) result = -result;
                if (y < 0) result += 32768;
            }
            CHECK(scr_render_angle_magnitude((uint16_t)(uint32_t)x, (uint16_t)(uint32_t)y,
                    reciprocal, 4096, magnitude, 4096, &angle, &length) == SCR_OK);
            CHECK(angle == (uint16_t)(uint32_t)result);
            CHECK(length == (uint16_t)(large + small / 2u));
        }
    CHECK(scr_render_angle_magnitude(0x8000u, 0, reciprocal, 4096, magnitude, 4096, &angle, &length) == SCR_BAD_ARGUMENT);
    CHECK(scr_render_angle_magnitude(0, 1, reciprocal, 4095, magnitude, 4096, &angle, &length) == SCR_BAD_SIZE);
    {
        scr_render_track_vertex v = {4000, 100, 8000, 20, 0, 0, 0};
        uint16_t px, py, divisor;
        CHECK(scr_render_project_track(&v, reciprocal, 4096, magnitude, 4096, &px, &py, &divisor) == SCR_OK);
        CHECK(px == 128 && py == 0xffffu && divisor == 10000);
        v.segment_config_loaded = 0x80;
        CHECK(scr_render_project_track(&v, reciprocal, 4096, magnitude, 4096, &px, &py, &divisor) == SCR_OK);
        CHECK(px == 24 && py == 0xffffu && divisor == 0x40a0u);
        v.depth = (uint16_t)(uint32_t)-8000;
        CHECK(scr_render_project_track(&v, reciprocal, 4096, magnitude, 4096, &px, &py, &divisor) == SCR_OK);
        CHECK(px == 30 && py == 0xffffu && divisor == 0x2160u);
    }
}

int main(void) {
    test_pixels_and_spans(); test_masked_objects(); test_rotation(); test_angle_tables();
    puts("Planar raster/masks, 10000 fixed-point rotations and angle/magnitude table checks passed");
    return 0;
}
