#ifndef SCR_SCENE_H
#define SCR_SCENE_H
#include "scr_track.h"

typedef struct { int32_t x, height, z; } scr_scene_vertex;
typedef struct { uint32_t vertex[4]; uint8_t segment; } scr_scene_quad;
typedef struct {
    scr_scene_vertex *vertices;
    scr_scene_quad *quads;
    size_t vertex_count, quad_count;
} scr_scene_mesh;
typedef struct {
    /* x/z: source geometry units (original world fixed value /4096).
     * height: source render-height units (cameraWorldY /2048 plus eye offset).
     */
    int32_t x, height, z;
    uint16_t pitch, yaw, roll;
} scr_scene_camera;
typedef struct { int32_t x, y; } scr_scene_point;
typedef struct {
    size_t quads_considered, quads_drawn, near_clipped, pixels_filled;
} scr_scene_stats;
typedef enum { SCR_SCENE_PARTIAL_NATIVE_ROAD = 1 } scr_scene_backend_mode;
scr_scene_backend_mode scr_scene_backend(void);

/* Exact source horizontal geometry/profile decoding, without camera effects. */
scr_status scr_scene_geometry_point(scr_track_context *track, unsigned segment,
                                    unsigned point, scr_scene_vertex *vertex);
/* Caller initializes mesh to {0}; free before rebuilding. No assets embedded. */
scr_status scr_scene_build(scr_track_context *track, scr_scene_mesh *mesh);
void scr_scene_free(scr_scene_mesh *mesh);
scr_status scr_scene_camera_from_game(const uint8_t *game, size_t size,
                                      scr_scene_camera *camera);
/* Non-gameplay inspection camera placed behind a recovered road strip. */
scr_status scr_scene_inspection_camera(const scr_scene_mesh *mesh,
                                       const uint8_t *game, size_t size,
                                       scr_scene_camera *camera);
/* New bounded native polygon raster backend. Logical viewport 256x128 is
 * composited at (32,16) into the original 320x200 four-plane framebuffer.
 * Uses even-odd scan conversion at pixel centers with exclusive right edges.
 */
scr_status scr_scene_fill_polygon(uint8_t *planar, size_t capacity,
                                  const scr_scene_point *points, size_t count,
                                  unsigned color, size_t *pixels);
typedef struct {
    uint16_t top_y, bottom_y, start_x, end_x;
    uint16_t samples[128];
    size_t count;
    uint8_t flags;
} scr_scene_source_edge;
/* Original drawClippedLine record generation. Coordinates must fit the
 * original routine's bounded non-overflow domain [-4096,4095]. Mode bit7 is
 * the original horizon-line mode. Samples run top_y-1 down to bottom_y.
 */
scr_status scr_scene_build_source_edge(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                                        uint8_t mode, scr_scene_source_edge *edge);
/* Uses original clipped edge sample rules and exclusive right-edge spans.
 * Convex polygon edge lists share original raster rules; generic even-odd
 * edge combination is still a native replacement for the full source queue.
 */
scr_status scr_scene_fill_source_polygon(uint8_t *planar, size_t capacity,
                                         const scr_scene_point *points, size_t count,
                                         unsigned color, size_t *pixels);
/* Original renderHorizon sky/ground partition, original clipped edge samples
 * and palette colors 7/13. preview bit7 omits the original 8-pixel adjustment.
 */
scr_status scr_scene_source_horizon(uint8_t *planar, size_t capacity,
                                     uint16_t viewport_center_y,
                                     uint16_t sine_roll, uint16_t cosine_roll,
                                     uint8_t preview);
typedef enum {
    SCR_SCENE_RIGHT_BARRIER, SCR_SCENE_RIGHT_BARRIER_EDGES,
    SCR_SCENE_LEFT_BARRIER, SCR_SCENE_LEFT_BARRIER_EDGES,
    SCR_SCENE_TRACK_SURFACE, SCR_SCENE_LEFT_ROAD_EDGE,
    SCR_SCENE_RIGHT_ROAD_EDGE, SCR_SCENE_OPPONENT,
    SCR_SCENE_RIGHT_SIDE_PANEL, SCR_SCENE_LEFT_SIDE_PANEL
} scr_scene_draw_operation;
typedef struct {
    const uint8_t *records;
    size_t records_size;
    uint16_t queue_offset, minimum_offset, current_offset, barrier_offset;
    uint16_t far_offset, opponent_offset, road_center;
    uint8_t order_mode, race_timer, opponent_relative;
} scr_scene_source_queue;
typedef scr_status (*scr_scene_draw_callback)(scr_scene_source_queue *queue,
                                               scr_scene_draw_operation operation,
                                               void *user);
/* Original renderTrackNear/renderTrackFar traversal and opponent gating.
 * Draw callbacks supply the leaf operations and may update source queue state,
 * as renderTrackSurface/renderBarrier do in the original. This controller does
 * not generate the original edge/visibility records or supply missing leaves.
 */
scr_status scr_scene_source_near(scr_scene_source_queue *queue,
                                 scr_scene_draw_callback draw, void *user);
scr_status scr_scene_source_far(scr_scene_source_queue *queue,
                                scr_scene_draw_callback draw, void *user);
/* Partial native scene path: real original track mesh, original cockpit and
 * source-validated angle/roll math, new near clipping/painter/raster ordering.
 * This is not the complete original gameplay rendering command pipeline.
 */
scr_status scr_scene_render(const scr_scene_mesh *mesh, const scr_scene_camera *camera,
                            const uint8_t *game, size_t size,
                            uint8_t *planar, size_t capacity, scr_scene_stats *stats);
typedef scr_status (*scr_scene_background)(const uint8_t *game,size_t size,
                                            uint8_t *planar,size_t capacity,void *user);
/* Same scene path, with an explicit background layer after the source horizon
 * and before the road. The legacy entry above supplies no additional layer. */
scr_status scr_scene_render_background(const scr_scene_mesh *mesh,const scr_scene_camera *camera,
                                        const uint8_t *game,size_t size,uint8_t *planar,
                                        size_t capacity,scr_scene_stats *stats,
                                        scr_scene_background background,void *user);
#endif
