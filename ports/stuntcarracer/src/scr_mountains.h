#ifndef SCR_MOUNTAINS_H
#define SCR_MOUNTAINS_H
#include "scr_scene.h"

#define SCR_MOUNTAIN_VERTICES 16u
#define SCR_MOUNTAIN_EDGES 32u
#define SCR_MOUNTAIN_POLYGONS 16u
typedef struct {uint8_t a,b;} scr_mountain_edge;
typedef struct {uint8_t color,count,edge[4];} scr_mountain_polygon;
typedef struct {
    scr_scene_point vertex[SCR_MOUNTAIN_VERTICES];
    scr_mountain_edge edge[SCR_MOUNTAIN_EDGES];
    scr_mountain_polygon polygon[SCR_MOUNTAIN_POLYGONS];
    unsigned vertices,edges,polygons;
    uint16_t screen_x,screen_y;
    int visible;
} scr_mountain_shape;
/* Original loadMountainData always selects table0, independent of track. */
scr_status scr_mountains_load(uint8_t *game,size_t size);
/* Exact source silhouette/variable-coordinate parsing and screen rotation. */
scr_status scr_mountains_shape(const uint8_t *game,size_t size,unsigned segment,
                                scr_mountain_shape *shape);
/* Native composition from source silhouettes/edge samples. Complete original
 * frame equality must be checked separately from geometry decoding. */
scr_status scr_mountains_render(const uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
#endif
