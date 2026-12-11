/* Portable translations of data operations in Vesuri/stuntcarracer tag 1.1.
 * _Decrypt: StuntCarRacerSlave.s; decompressRLEImage: StuntCarRacer.s.
 * Original game: Geoff Crammond / Microstyle (1989). See README for scope.
 */
#include "scr_data.h"

_Static_assert(sizeof(uint32_t) == 4, "32-bit game arithmetic required");

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}
static void write_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}

scr_status scr_load_disk(const uint8_t *disk, size_t size,
                         uint8_t *game, size_t capacity) {
    size_t i;
    if (!disk || !game) return SCR_BAD_ARGUMENT;
    if (size != SCR_DISK_SIZE || capacity < SCR_DATA_SIZE) return SCR_BAD_SIZE;
    if (read_be32(disk + 0x2c00) == UINT32_C(0x6000007a)) {
        uint32_t key = UINT32_C(0x59f3a592);
        /* Dynamic BTST on a data register uses the low five bits of its index:
         * 0xc905b365 -> bit 5, 0xa0cff27b -> bit 27. Unsigned wrap is intentional.
         * Process the canary prefix too, then omit it from the destination.
         */
        for (i = 0; i < SCR_DATA_SIZE + 4u; i += 4) {
            uint32_t decoded;
            key <<= 1;
            if (((key >> 5) ^ (key >> 27)) & 1u) ++key;
            decoded = read_be32(disk + 0xe898u + i) + key;
            if (i != 0) write_be32(game + i - 4u, decoded);
            key += decoded;
        }
    } else {
        if (read_be32(disk + 0xdc00) != UINT32_C(0x207c0000))
            return SCR_BAD_VERSION;
        for (i = 0; i < SCR_DATA_SIZE; ++i) game[i] = disk[0xdc00u + i];
    }
    /* This is a structural signature, not authentication of the complete game. */
    return read_be32(game) == UINT32_C(0x207c0000) ? SCR_OK : SCR_BAD_VERSION;
}

scr_status scr_read_track(const uint8_t *game, size_t size,
                          unsigned index, scr_track *track) {
    size_t i;
    uint32_t encoded, offset;
    if (!game || !track) return SCR_BAD_ARGUMENT;
    if (size < SCR_DATA_SIZE) return SCR_BAD_SIZE;
    if (index >= SCR_TRACK_COUNT) return SCR_BAD_TRACK;
    /* The original uses MOVE.W + ROL.W #8: this table is little endian even
     * though the CPU and image palettes are big endian.
     */
    encoded = game[0x109a2u + index * 2u] |
              ((uint32_t)game[0x109a3u + index * 2u] << 8);
    offset = 0x10882u + ((encoded - 0xb100u) & 0xffffu);
    if (offset > size || size - offset < sizeof(track->header)) return SCR_BAD_TRACK;
    for (i = 0; i < 16; ++i) track->name[i] = (char)game[0x106aau + index * 16u + i];
    track->name[16] = '\0';
    track->data_offset = offset;
    for (i = 0; i < sizeof(track->header); ++i) track->header[i] = game[offset + i];
    return SCR_OK;
}

scr_status scr_decode_image(const uint8_t *source, size_t size,
                            uint8_t *planar, size_t capacity, size_t *consumed) {
    size_t input = 0;
    unsigned y, plane;
    if (!source || !planar || !consumed) return SCR_BAD_ARGUMENT;
    *consumed = 0;
    if (capacity < SCR_PLANAR_SIZE) return SCR_BAD_SIZE;
    for (y = 0; y < SCR_HEIGHT; ++y) {
        for (plane = 0; plane < 4; ++plane) {
            unsigned x = 0;
            while (x < 40) {
                uint8_t control, value = 0;
                unsigned count, j;
                int repeat;
                if (input >= size) return SCR_TRUNCATED;
                control = source[input++];
                if (control == 0x80) continue; /* NEG.B leaves 0x80 negative */
                repeat = control > 0x80;
                count = repeat ? 257u - control : (unsigned)control + 1u;
                if (count > 40u - x) return SCR_BAD_RLE;
                if (repeat) {
                    if (input >= size) return SCR_TRUNCATED;
                    value = source[input++];
                } else if (count > size - input) return SCR_TRUNCATED;
                for (j = 0; j < count; ++j) {
                    planar[plane * SCR_PLANE_SIZE + y * 40u + x++] =
                        repeat ? value : source[input++];
                }
            }
        }
    }
    *consumed = input;
    return SCR_OK;
}

scr_status scr_deinterleave_words(const uint8_t *source, size_t size,
                                  uint8_t *planar, size_t capacity) {
    unsigned word, plane;
    if (!source || !planar) return SCR_BAD_ARGUMENT;
    if (size < SCR_PLANAR_SIZE || capacity < SCR_PLANAR_SIZE) return SCR_BAD_SIZE;
    for (word = 0; word < SCR_PLANE_SIZE / 2u; ++word)
        for (plane = 0; plane < 4; ++plane) {
            unsigned input = word * 8u + plane * 2u;
            unsigned output = plane * SCR_PLANE_SIZE + word * 2u;
            planar[output] = source[input];
            planar[output + 1] = source[input + 1];
        }
    return SCR_OK;
}

static uint8_t expand_channel(unsigned value) {
    value &= 7u;
    return (uint8_t)(((value << 1) | (value != 0)) * 17u);
}

scr_status scr_planar_rgb(const uint8_t *planar, size_t planar_size,
                          const uint8_t *palette, size_t palette_size,
                          uint8_t *rgb, size_t capacity) {
    unsigned x, y, plane;
    if (!planar || !palette || !rgb) return SCR_BAD_ARGUMENT;
    if (planar_size < SCR_PLANAR_SIZE || palette_size < 32 || capacity < SCR_RGB_SIZE)
        return SCR_BAD_SIZE;
    for (y = 0; y < SCR_HEIGHT; ++y) {
        for (x = 0; x < SCR_WIDTH; ++x) {
            unsigned color = 0, entry, pixel = (y * SCR_WIDTH + x) * 3u;
            for (plane = 0; plane < 4; ++plane)
                color |= (((unsigned)planar[plane * SCR_PLANE_SIZE + y * 40u + x / 8u] >>
                           (7u - x % 8u)) & 1u) << plane;
            entry = ((unsigned)palette[color * 2u] << 8) | palette[color * 2u + 1u];
            rgb[pixel] = expand_channel(entry >> 8);
            rgb[pixel + 1] = expand_channel(entry >> 4);
            rgb[pixel + 2] = expand_channel(entry);
        }
    }
    return SCR_OK;
}

const char *scr_status_string(scr_status status) {
    switch (status) {
    case SCR_OK: return "ok";
    case SCR_BAD_ARGUMENT: return "invalid argument";
    case SCR_BAD_SIZE: return "unexpected image or buffer size";
    case SCR_BAD_VERSION: return "unsupported or damaged game image";
    case SCR_TRUNCATED: return "truncated image stream";
    case SCR_BAD_RLE: return "image run crosses a scanline boundary";
    case SCR_BAD_TRACK: return "invalid track index or offset";
    case SCR_NO_MEMORY: return "out of memory";
    default: return "unknown error";
    }
}
