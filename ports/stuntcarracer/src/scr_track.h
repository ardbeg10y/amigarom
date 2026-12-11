#ifndef SCR_TRACK_H
#define SCR_TRACK_H
#include "scr_data.h"

#define SCR_MAX_SEGMENTS 100u
typedef struct {
    uint8_t *data;
    size_t size;
    uint32_t geometry_base, track_offsets_offset;
    scr_status fault;
} scr_track_context;

typedef struct {
    uint8_t properties, grid_coordinate, geometry_index, alternate_geometry_index;
    uint16_t world_position, height_primary, height_alternate;
    uint32_t geometry_definition, primary_curve, alternate_curve;
    uint8_t point_limit, steering_flags;
} scr_track_segment;

scr_status scr_track_init(scr_track_context *track, uint8_t *data, size_t size);
/* Expand an original track into the original game-state tables. Also executes
 * original difficulty/RNG/visibility logic. Set currentTrackID before calling,
 * as the original's D1 track argument does not change that separate state byte.
 */
scr_status scr_track_expand(scr_track_context *track, unsigned track_index);
/* Load segment configuration exactly as the D1-parameter routine; this does
 * not change currentSegmentIndex. All geometry addresses are data offsets.
 */
scr_status scr_track_load_segment(scr_track_context *track, uint8_t segment);
scr_status scr_track_read_interpolation(scr_track_context *track, uint8_t index,
                                        int alternate, uint8_t *value);
/* Original getTrackDataPoint: even indices sample primary, odd alternate. */
scr_status scr_track_get_point(scr_track_context *track, uint8_t index, uint16_t *height);
/* Advance/retreat and write currentSegmentIndex; previous!=0 means retreat. */
scr_status scr_track_advance(scr_track_context *track, int previous, uint8_t *segment);
/* Read expanded tables and offsets without modifying game state. */
scr_status scr_track_get_segment(scr_track_context *track, uint8_t segment,
                                  scr_track_segment *result);
/* initializeLookupTables: build the original 16x16 coordinate->segment grid. */
scr_status scr_track_build_grid(scr_track_context *track);
/* Uses original trackViewOffset/gridLookup state bytes. On outside!=0, the
 * segment output retains the original D0 sum and coordinate remains unchanged.
 */
scr_status scr_track_lookup_grid(scr_track_context *track, uint8_t *coordinate,
                                  uint8_t *segment, int *outside);
scr_status scr_track_adjust_grid(scr_track_context *track, uint8_t coordinate,
                                  uint8_t sub_x, uint8_t sub_z,
                                  uint8_t *out_coordinate, uint8_t *segment);
/* calculateTrackPosition: progression, rendering-loop and visibility fields. */
scr_status scr_track_position(scr_track_context *track);
#endif
