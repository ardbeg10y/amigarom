#ifndef SCR_TRACKDRAW_H
#define SCR_TRACKDRAW_H
#include "scr_scene.h"

/* Original big-endian edge records addressed by low-24-bit virtual handles.
 * A record is top,bottom,start-x,end-x, one sample per row, then 0x8000.
 * No handle is converted to a host pointer before validating its range. */
typedef struct {
    uint8_t *edges;
    size_t edges_size, edge_used;
    uint32_t edge_base;
    uint8_t *planar;
    size_t planar_size;
    uint8_t track_rendering_enable;
    uint8_t *game;
    size_t game_size;
    size_t pixels;
} scr_trackdraw;

/* Source renderQuadrilateral/scanlinePolygonFill, including the shared
 * two-edge transition budget and negative track-rendering flag abort. */
scr_status scr_trackdraw_quad(scr_trackdraw *draw, const uint32_t handles[4], unsigned color);
scr_status scr_trackdraw_triangle(scr_trackdraw *draw, const uint32_t handles[3], unsigned color);
/* Source initializeEdgeSortBuffers + active-edge split/restore raster.
 * pivot is the initial edge (edgeSortBuffer in the original); entries before
 * pivot are the prepended chain. orientation is that initial queue flag byte.
 * Maximum 128 edges; includes non-convex active-edge splits. */
scr_status scr_trackdraw_polygon(scr_trackdraw *draw, const uint32_t *handles,
                                 size_t count, size_t pivot, uint8_t orientation,
                                 unsigned color);
scr_status scr_trackdraw_edge(scr_trackdraw *draw, uint32_t handle, unsigned color);
/* Callback for scr_scene_source_near/far. Opponent dispatch is deliberately
 * returned as SCR_BAD_ARGUMENT; caller routes it to the opponent module. */
scr_status scr_trackdraw_queue(scr_scene_source_queue *queue,
                               scr_scene_draw_operation operation, void *draw);
#endif
