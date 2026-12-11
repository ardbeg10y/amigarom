#include "scr_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static void put_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}
static uint32_t get_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void test_loader(void) {
    uint8_t *disk = calloc(SCR_DISK_SIZE, 1), *expected = malloc(SCR_DATA_SIZE);
    uint8_t *out = malloc(SCR_DATA_SIZE);
    size_t i;
    uint32_t key;
    scr_track track;
    CHECK(disk && expected && out);
    for (i = 0; i < SCR_DATA_SIZE; ++i) expected[i] = (uint8_t)(i * 31u + i / 131u);
    put_be32(expected, UINT32_C(0x207c0000));
    memcpy(expected + 0x106aa, "SYNTHETIC TRACK ", 16);
    expected[0x109a2] = 0x10; expected[0x109a3] = 0xb1;
    memcpy(disk + 0xdc00, expected, SCR_DATA_SIZE);
    CHECK(scr_load_disk(disk, SCR_DISK_SIZE, out, SCR_DATA_SIZE) == SCR_OK);
    CHECK(!memcmp(out, expected, SCR_DATA_SIZE));
    CHECK(scr_read_track(out, SCR_DATA_SIZE, 0, &track) == SCR_OK);
    CHECK(!strcmp(track.name, "SYNTHETIC TRACK "));
    CHECK(track.data_offset == 0x10892);
    CHECK(scr_read_track(out, SCR_DATA_SIZE, 8, &track) == SCR_BAD_TRACK);
    CHECK(scr_load_disk(disk, SCR_DISK_SIZE - 1, out, SCR_DATA_SIZE) == SCR_BAD_SIZE);
    CHECK(scr_load_disk(disk, SCR_DISK_SIZE, out, SCR_DATA_SIZE - 1) == SCR_BAD_SIZE);
    disk[0xdc00] ^= 1;
    CHECK(scr_load_disk(disk, SCR_DISK_SIZE, out, SCR_DATA_SIZE) == SCR_BAD_VERSION);
    /* Construct encrypted input from known plaintext, including a distinct
     * canary. This tests key wrap, feedback and skipping exactly one longword.
     */
    memset(disk, 0, SCR_DISK_SIZE);
    put_be32(disk + 0x2c00, UINT32_C(0x6000007a));
    key = UINT32_C(0x59f3a592);
    for (i = 0; i < SCR_DATA_SIZE + 4u; i += 4u) {
        uint32_t plain = i ? get_be32(expected + i - 4u) : UINT32_C(0xdeadbeef);
        uint32_t shifted = key * 2u;
        unsigned bit5 = (shifted & (UINT32_C(1) << 5)) != 0;
        unsigned bit27 = (shifted & (UINT32_C(1) << 27)) != 0;
        key = shifted + (bit5 != bit27);
        put_be32(disk + 0xe898u + i, plain - key);
        key += plain;
    }
    CHECK(scr_load_disk(disk, SCR_DISK_SIZE, out, SCR_DATA_SIZE) == SCR_OK);
    CHECK(!memcmp(out, expected, SCR_DATA_SIZE));
    free(out); free(expected); free(disk);
}

static void test_images(void) {
    uint8_t encoded[32800], *planes = malloc(SCR_PLANAR_SIZE), *rgb = malloc(SCR_RGB_SIZE);
    uint8_t palette[32] = {0};
    size_t input = 0, used = 0;
    unsigned y, plane, x;
    CHECK(planes && rgb);
    /* Four distinct bitplanes, including no-op controls. */
    for (y = 0; y < SCR_HEIGHT; ++y) for (plane = 0; plane < 4; ++plane) {
        encoded[input++] = 0x80;
        encoded[input++] = 0xd9; /* repeat 40 */
        encoded[input++] = (plane == 0 || plane == 2) ? 0xff : 0;
    }
    CHECK(scr_decode_image(encoded, input, planes, SCR_PLANAR_SIZE, &used) == SCR_OK);
    CHECK(used == input);
    palette[10] = 0x05; palette[11] = 0x32; /* palette index 5 -> bb7755 */
    CHECK(scr_planar_rgb(planes, SCR_PLANAR_SIZE, palette, 32, rgb, SCR_RGB_SIZE) == SCR_OK);
    for (x = 0; x < SCR_RGB_SIZE; x += 3) {
        CHECK(rgb[x] == 0xbb && rgb[x + 1] == 0x77 && rgb[x + 2] == 0x55);
    }
    CHECK(scr_decode_image(encoded, input - 1, planes, SCR_PLANAR_SIZE, &used) == SCR_TRUNCATED);
    encoded[0] = 0xd8; /* would write 41 bytes into a 40-byte row */
    CHECK(scr_decode_image(encoded, input, planes, SCR_PLANAR_SIZE, &used) == SCR_BAD_RLE);
    input = 0;
    for (y = 0; y < SCR_HEIGHT; ++y) for (plane = 0; plane < 4; ++plane) {
        encoded[input++] = 39; /* 40 literal bytes */
        for (x = 0; x < 40; ++x) encoded[input++] = (uint8_t)(x + y + plane);
    }
    CHECK(scr_decode_image(encoded, input, planes, SCR_PLANAR_SIZE, &used) == SCR_OK);
    CHECK(used == input);
    for (y = 0; y < SCR_HEIGHT; ++y) for (plane = 0; plane < 4; ++plane)
        for (x = 0; x < 40; ++x)
            CHECK(planes[plane * SCR_PLANE_SIZE + y * 40u + x] == (uint8_t)(x + y + plane));
    CHECK(scr_planar_rgb(planes, SCR_PLANAR_SIZE, palette, 31, rgb, SCR_RGB_SIZE) == SCR_BAD_SIZE);
    for (x = 0; x < SCR_PLANAR_SIZE; ++x) encoded[x] = (uint8_t)(x * 7u + x / 97u);
    CHECK(scr_deinterleave_words(encoded, SCR_PLANAR_SIZE, planes, SCR_PLANAR_SIZE) == SCR_OK);
    for (x = 0; x < SCR_PLANE_SIZE / 2u; ++x) for (plane = 0; plane < 4; ++plane) {
        CHECK(planes[plane * SCR_PLANE_SIZE + x * 2u] == encoded[x * 8u + plane * 2u]);
        CHECK(planes[plane * SCR_PLANE_SIZE + x * 2u + 1] == encoded[x * 8u + plane * 2u + 1]);
    }
    free(rgb); free(planes);
}

int main(void) {
    test_loader(); test_images();
    puts("Loader, encryption feedback, bounds, track metadata, RLE and RGB checks passed");
    return 0;
}
