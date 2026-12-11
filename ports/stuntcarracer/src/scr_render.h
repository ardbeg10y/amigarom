#ifndef SCR_RENDER_H
#define SCR_RENDER_H
#include "scr_data.h"

/* A 320x200, four-plane buffer, plane stride 8000 bytes and row stride 40.
 * Coordinates are bounded by the caller-facing functions, not native pointers.
 */
scr_status scr_render_pixel(uint8_t *planar, size_t capacity,
                            unsigned x, unsigned y, unsigned color);
/* The right edge is exclusive, matching drawHorizontalLine/fillHorizontalSpan. */
scr_status scr_render_span(uint8_t *planar, size_t capacity,
                           unsigned x_begin, unsigned x_end, unsigned y, unsigned color);
/* Source consists of big-endian mask, plane0, plane1, plane2, plane3 words
 * per 16-pixel cell. Implements (destination & mask) | source for every plane.
 * Word-aligned rectangles must fit. Source and destination must not overlap.
 */
scr_status scr_render_masked_object(uint8_t *planar, size_t capacity,
                                    unsigned x_word, unsigned y,
                                    unsigned width_words, unsigned height,
                                    const uint8_t *source, size_t source_size);
/* Inputs and outputs hold 68k word bit patterns, including signed Q15 trig.
 * Preserves ASL.L/SWAP and word-width wrap in projectVertexToScreen.
 */
scr_status scr_render_rotate_vertex(uint16_t x, uint16_t y,
                                    uint16_t sin_roll, uint16_t cos_roll,
                                    uint16_t *screen_x, uint16_t *screen_y);
/* calculateDivision is an angle lookup, despite the original label.
 * reciprocal and magnitude tables are 4096-byte big-endian word tables from
 * gameData+0xe546 and +0xf546. Also translates calculateVectorMagnitude.
 * -32768 inputs cannot be absolutized as positive 68k words and are rejected.
 */
scr_status scr_render_angle_magnitude(uint16_t x, uint16_t y,
                                      const uint8_t *reciprocal, size_t reciprocal_size,
                                      const uint8_t *magnitude_table, size_t magnitude_size,
                                      uint16_t *angle, uint16_t *magnitude);
typedef struct {
    uint16_t x, height, depth;
    uint16_t camera_height, camera_yaw, viewport_center_y;
    uint8_t segment_config_loaded; /* bit 7 selects the special projection */
} scr_render_track_vertex;
/* projectTrackXToScreen + transformCoordinate; outputs feed rotate_vertex. */
scr_status scr_render_project_track(const scr_render_track_vertex *vertex,
                                    const uint8_t *reciprocal, size_t reciprocal_size,
                                    const uint8_t *magnitude_table, size_t magnitude_size,
                                    uint16_t *projected_x, uint16_t *projected_y,
                                    uint16_t *depth_divisor);
#endif
