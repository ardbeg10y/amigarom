#ifndef SCR_VISIBILITY_H
#define SCR_VISIBILITY_H
#include "scr_scene.h"

#define SCR_VIS_EDGE_BASE UINT32_C(0x1000)
#define SCR_VIS_EDGE_LIMIT 10000u
#define SCR_VIS_EDGE_STORAGE (SCR_VIS_EDGE_LIMIT+272u)
#define SCR_VIS_QUEUE_SIZE 0x670u

typedef struct {
    uint8_t *data;
    size_t size;
    uint8_t edges[SCR_VIS_EDGE_STORAGE];
    uint8_t queue[SCR_VIS_QUEUE_SIZE];
    uint8_t render_buffer[0x80];
    uint8_t segment_geometry[0x4b0];
    uint32_t segment_data[0x50];
    size_t edge_used;
    scr_status fault;
} scr_visibility;

scr_status scr_visibility_init(scr_visibility *visibility,uint8_t *game,size_t size);
scr_status scr_visibility_prepare(scr_visibility *visibility);
scr_status scr_visibility_clear(scr_visibility *visibility);
scr_status scr_visibility_camera(scr_visibility *visibility);
scr_status scr_visibility_view_segment(scr_visibility *visibility,uint8_t segment);
/* Draw original indexed coordinate pairs into the source queue; advances edge
 * storage but does not advance the caller-owned game queue-offset field.
 */
scr_status scr_visibility_line(scr_visibility *visibility,uint16_t from,uint16_t to);
scr_status scr_visibility_edge(const scr_visibility *visibility,uint32_t handle,
                                const uint8_t **record,size_t *length);
/* Opponent updateCoordinateTransforms: index is the D1 word, changed to its
 * original low byte on return. Source pair offset is D2 into trackCoordinatesX.
 */
scr_status scr_visibility_update_coordinate(scr_visibility *visibility,
                                             uint16_t *index,uint16_t pair_offset);
scr_status scr_visibility_project_x(scr_visibility *visibility,uint16_t index);
scr_status scr_visibility_project_y(scr_visibility *visibility,uint16_t index);
/* conditional!=0 is apply3DTransformation; zero is applyScreenSpaceRotation. */
scr_status scr_visibility_rotate(scr_visibility *visibility,uint16_t index,int conditional);
/* Original6079, D2 byte index advanced by4, writes original tempWord1/2. */
scr_status scr_visibility_interpolate(scr_visibility *visibility,uint8_t *coordinate_offset);
scr_status scr_visibility_shift(scr_visibility *visibility);
scr_status scr_visibility_draw_far_lines(scr_visibility *visibility);
scr_status scr_visibility_generate_edges(scr_visibility *visibility);
scr_status scr_visibility_process_segments(scr_visibility *visibility);
/* Original drawTrackSegmentWireframe entry used by track preview. Caller has
 * transformed the segment, set queue=min+16, reset shared edge storage and
 * supplied the original zero current/previous/processed row scratch. */
scr_status scr_visibility_preview_edges(scr_visibility *visibility);
/* segment_data entries are validated byte offsets into segment_geometry. */
scr_status scr_visibility_process_visibility(scr_visibility *visibility);
scr_status scr_visibility_process_render_data(scr_visibility *visibility);
scr_status scr_visibility_characteristics(scr_visibility *visibility,uint8_t progression);
scr_status scr_visibility_interpolate_pair(scr_visibility *visibility,uint8_t from,uint8_t to,uint16_t blend);
scr_status scr_visibility_load_vertex(scr_visibility *visibility,uint16_t index,uint16_t pair_offset);
/* Bind the produced native offset-based records to the source draw controller. */
scr_status scr_visibility_queue_state(const scr_visibility *visibility,scr_scene_source_queue *queue);
#endif
