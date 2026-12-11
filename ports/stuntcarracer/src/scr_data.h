#ifndef SCR_DATA_H
#define SCR_DATA_H
#include <stddef.h>
#include <stdint.h>

#define SCR_DISK_SIZE 468480u
#define SCR_DATA_SIZE 408540u
#define SCR_TRACK_COUNT 8u
#define SCR_WIDTH 320u
#define SCR_HEIGHT 200u
#define SCR_PLANE_SIZE 8000u
#define SCR_PLANAR_SIZE 32000u
#define SCR_RGB_SIZE (SCR_WIDTH * SCR_HEIGHT * 3u)

typedef enum {
    SCR_OK, SCR_BAD_ARGUMENT, SCR_BAD_SIZE, SCR_BAD_VERSION,
    SCR_TRUNCATED, SCR_BAD_RLE, SCR_BAD_TRACK, SCR_NO_MEMORY
} scr_status;

typedef struct {
    char name[17];
    uint32_t data_offset;
    uint8_t header[6];
} scr_track;

/* Caller owns all buffers. Disk/game offsets are integers, never host pointers. */
scr_status scr_load_disk(const uint8_t *disk, size_t disk_size,
                         uint8_t *game, size_t game_capacity);
scr_status scr_read_track(const uint8_t *game, size_t size,
                          unsigned index, scr_track *track);
/* 200 scanlines, each containing four independently encoded 40-byte rows. */
scr_status scr_decode_image(const uint8_t *source, size_t source_size,
                            uint8_t *planar, size_t capacity, size_t *consumed);
/* Menu data stores one 16-bit word from each plane in alternating order. */
scr_status scr_deinterleave_words(const uint8_t *source, size_t source_size,
                                  uint8_t *planar, size_t capacity);
/* Original palettes use 3-bit channels in nibbles; copyPaletteToCopperlist
 * doubles each channel and sets its low bit when nonzero before presentation.
 */
scr_status scr_planar_rgb(const uint8_t *planar, size_t planar_size,
                          const uint8_t *palette_be, size_t palette_size,
                          uint8_t *rgb, size_t rgb_capacity);
const char *scr_status_string(scr_status status);
#endif
