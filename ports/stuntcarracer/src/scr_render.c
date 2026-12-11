/* Bounded native translations from StuntCarRacer.s, Vesuri tag 1.1.
 * Pixel/span: 15153, 15200, 15607, 15632. Masked object: 19900.
 * Roll projection: 11685. Angle/magnitude tables: 13681, 13739.
 * Hardware DMA, copper lists, polygon edges and presentation are not emulated.
 */
#include "scr_render.h"

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static void put16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8); p[1] = (uint8_t)value;
}
static int32_t signed16(uint16_t value) {
    return value < 0x8000u ? (int32_t)value : (int32_t)value - 65536;
}
static uint16_t asr16(uint16_t value, unsigned shift) {
    uint32_t result = (uint32_t)value >> shift;
    if (value & 0x8000u) result |= UINT32_C(0xffff) << (16u - shift);
    return (uint16_t)result;
}
static uint16_t mul_q15(uint16_t a, uint16_t b) {
    int32_t product = signed16(a) * signed16(b);
    /* ASL.L #1 wraps before SWAP; -32768 * -32768 therefore yields 0x8000. */
    return (uint16_t)(((uint32_t)product << 1) >> 16);
}

scr_status scr_render_pixel(uint8_t *planar, size_t capacity,
                            unsigned x, unsigned y, unsigned color) {
    unsigned plane;
    uint8_t bit;
    if (!planar) return SCR_BAD_ARGUMENT;
    if (capacity < SCR_PLANAR_SIZE) return SCR_BAD_SIZE;
    if (x >= SCR_WIDTH || y >= SCR_HEIGHT || color >= 16u) return SCR_BAD_ARGUMENT;
    bit = (uint8_t)(0x80u >> (x % 8u));
    for (plane = 0; plane < 4; ++plane) {
        size_t offset = plane * SCR_PLANE_SIZE + y * 40u + x / 8u;
        planar[offset] = (uint8_t)((planar[offset] & (uint8_t)~bit) |
                                  ((color & (1u << plane)) ? bit : 0u));
    }
    return SCR_OK;
}

scr_status scr_render_span(uint8_t *planar, size_t capacity,
                           unsigned begin, unsigned end, unsigned y, unsigned color) {
    unsigned first_word, last_word, word, plane;
    if (!planar) return SCR_BAD_ARGUMENT;
    if (capacity < SCR_PLANAR_SIZE) return SCR_BAD_SIZE;
    if (begin > end || end > SCR_WIDTH || y >= SCR_HEIGHT || color >= 16u)
        return SCR_BAD_ARGUMENT;
    if (begin == end) return SCR_OK;
    first_word = begin / 16u; last_word = (end - 1u) / 16u;
    for (word = first_word; word <= last_word; ++word) {
        unsigned left = word == first_word ? begin % 16u : 0u;
        unsigned right = word == last_word ? (end - 1u) % 16u + 1u : 16u;
        uint16_t mask = (uint16_t)((0xffffu >> left) & (0xffffu << (16u - right)));
        for (plane = 0; plane < 4; ++plane) {
            size_t offset = plane * SCR_PLANE_SIZE + y * 40u + word * 2u;
            uint16_t value = be16(planar + offset);
            value = (uint16_t)((value & (uint16_t)~mask) |
                              ((color & (1u << plane)) ? mask : 0u));
            put16(planar + offset, value);
        }
    }
    return SCR_OK;
}

scr_status scr_render_masked_object(uint8_t *planar, size_t capacity,
                                    unsigned x_word, unsigned y,
                                    unsigned width_words, unsigned height,
                                    const uint8_t *source, size_t source_size) {
    unsigned row, word, plane;
    size_t required;
    if (!planar || !source) return SCR_BAD_ARGUMENT;
    if (capacity < SCR_PLANAR_SIZE) return SCR_BAD_SIZE;
    if (x_word >= 20u || y >= SCR_HEIGHT || width_words == 0 || height == 0 ||
        width_words > 20u - x_word || height > SCR_HEIGHT - y) return SCR_BAD_ARGUMENT;
    required = (size_t)width_words * height * 10u;
    if (source_size < required) return SCR_TRUNCATED;
    for (row = 0; row < height; ++row) for (word = 0; word < width_words; ++word) {
        size_t input = ((size_t)row * width_words + word) * 10u;
        uint16_t mask = be16(source + input);
        for (plane = 0; plane < 4; ++plane) {
            size_t output = plane * SCR_PLANE_SIZE + (y + row) * 40u + (x_word + word) * 2u;
            uint16_t value = (uint16_t)((be16(planar + output) & mask) |
                                       be16(source + input + 2u + plane * 2u));
            put16(planar + output, value);
        }
    }
    return SCR_OK;
}

scr_status scr_render_rotate_vertex(uint16_t x, uint16_t y,
                                    uint16_t sine, uint16_t cosine,
                                    uint16_t *screen_x, uint16_t *screen_y) {
    uint16_t a, b;
    if (!screen_x || !screen_y || screen_x == screen_y) return SCR_BAD_ARGUMENT;
    a = (uint16_t)((uint32_t)mul_q15(cosine, x) + mul_q15(sine, y));
    b = (uint16_t)((uint32_t)mul_q15(cosine, y) - mul_q15(sine, x));
    *screen_x = (uint16_t)((uint32_t)asr16(a, 2) + 128u);
    *screen_y = (uint16_t)((uint32_t)asr16(b, 2) + 64u);
    return SCR_OK;
}

scr_status scr_render_angle_magnitude(uint16_t x, uint16_t y,
                                      const uint8_t *reciprocal, size_t reciprocal_size,
                                      const uint8_t *table, size_t table_size,
                                      uint16_t *angle, uint16_t *magnitude) {
    uint32_t ax, ay, small, large, quotient, index, result;
    uint16_t angle_bits;
    if (!reciprocal || !table || !angle || !magnitude || angle == magnitude)
        return SCR_BAD_ARGUMENT;
    if (reciprocal_size < 4096u || table_size < 4096u) return SCR_BAD_SIZE;
    if (x == 0x8000u || y == 0x8000u) return SCR_BAD_ARGUMENT;
    ax = x & 0x8000u ? (uint32_t)(-signed16(x)) : x;
    ay = y & 0x8000u ? (uint32_t)(-signed16(y)) : y;
    if (ax == ay) {
        quotient = 0xffffu; angle_bits = 0x2000u;
    } else {
        quotient = ((ax < ay ? ax : ay) << 16) / (ax < ay ? ay : ax);
        index = (quotient >> 4) & 0xfffeu;
        angle_bits = be16(reciprocal + index);
        if (ay < ax) {
            if (!((x ^ y) & 0x8000u)) angle_bits = (uint16_t)(0u - angle_bits);
            angle_bits = (uint16_t)((uint32_t)angle_bits + (x & 0x8000u ? 0xc000u : 0x4000u));
        } else {
            if ((x ^ y) & 0x8000u) angle_bits = (uint16_t)(0u - angle_bits);
            if (y & 0x8000u) angle_bits = (uint16_t)((uint32_t)angle_bits + 0x8000u);
        }
    }
    if (ax == ay) {
        if ((x ^ y) & 0x8000u) angle_bits = (uint16_t)(0u - angle_bits);
        if (y & 0x8000u) angle_bits = (uint16_t)((uint32_t)angle_bits + 0x8000u);
    }
    small = ax < ay ? ax : ay; large = ax < ay ? ay : ax;
    index = (quotient >> 4) & 0xfffeu;
    result = ((uint32_t)be16(table + index) * small) >> 16;
    *angle = angle_bits; *magnitude = (uint16_t)(result + large);
    return SCR_OK;
}

scr_status scr_render_project_track(const scr_render_track_vertex *v,
                                    const uint8_t *reciprocal, size_t reciprocal_size,
                                    const uint8_t *table, size_t table_size,
                                    uint16_t *projected_x, uint16_t *projected_y,
                                    uint16_t *depth_divisor) {
    uint16_t x, depth, divisor, angle, unused, projected_height, px, py;
    scr_status status;
    if (!v || !projected_x || !projected_y || !depth_divisor ||
        projected_x == projected_y || projected_x == depth_divisor ||
        projected_y == depth_divisor) return SCR_BAD_ARGUMENT;
    x = v->x; depth = v->depth;
    if (v->segment_config_loaded & 0x80u) {
        x = asr16(x, 1); depth = asr16(depth, 1);
        /* ADD.B #$31,perspectiveDepthDivisor updates the high byte of the
         * big-endian word in memory, not its numerical low byte.
         */
        divisor = (uint16_t)(((uint32_t)depth & 0xffu) |
                             ((((uint32_t)depth >> 8) + 0x31u) & 0xffu) << 8);
        depth = (uint16_t)((uint32_t)asr16(depth, 1) + 0x4900u);
        status = scr_render_angle_magnitude(x, depth, reciprocal, reciprocal_size,
                                            table, table_size, &angle, &unused);
    } else {
        status = scr_render_angle_magnitude(x, depth, reciprocal, reciprocal_size,
                                            table, table_size, &angle, &divisor);
    }
    if (status != SCR_OK) return status;
    px = asr16((uint16_t)((uint32_t)angle - v->camera_yaw), 3);
    projected_height = (uint16_t)(0u - (uint16_t)((uint32_t)v->height - v->camera_height));
    projected_height = asr16(projected_height, 2);
    if (v->segment_config_loaded & 0x80u) projected_height = mul_q15(projected_height, 0x4c1bu);
    status = scr_render_angle_magnitude(projected_height, divisor,
                                        reciprocal, reciprocal_size, table, table_size,
                                        &angle, &unused);
    if (status != SCR_OK) return status;
    py = asr16((uint16_t)((uint32_t)angle - v->viewport_center_y), 3);
    *projected_x = px; *projected_y = py; *depth_divisor = divisor;
    return SCR_OK;
}
