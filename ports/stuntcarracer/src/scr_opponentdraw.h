#ifndef SCR_OPPONENTDRAW_H
#define SCR_OPPONENTDRAW_H
#include "scr_data.h"

typedef struct scr_opponentdraw scr_opponentdraw;
/* These are original pipeline leaves, not optional notifications. Project
 * performs updateCoordinateTransforms(d1,d2); edge performs drawClippedLine
 * using the current queue offset and game coordinate arrays. Quad consumes
 * four low24 virtual edge handles in source A0..A3 order, with high flags
 * already rejected by the controller. Implementations must preserve source
 * game-state side effects. No handle is a native pointer.
 */
typedef scr_status (*scr_opponentdraw_project)(scr_opponentdraw *,uint16_t d1,uint16_t d2,void *);
typedef scr_status (*scr_opponentdraw_edge)(scr_opponentdraw *,uint16_t from,uint16_t to,void *);
typedef scr_status (*scr_opponentdraw_quad)(scr_opponentdraw *,const uint32_t edges[4],uint8_t color,void *);
struct scr_opponentdraw {
    uint8_t *game;size_t size;
    uint8_t *queue;size_t queue_size;
    scr_opponentdraw_project project;
    scr_opponentdraw_edge edge;
    scr_opponentdraw_quad quad;
    void *user;
};
/* Entire original clampAndSetupCoordinates and 2D shape preparation, including
 * all32 source edge calls. Projection and source edge-record production are
 * explicit required callbacks. */
scr_status scr_opponentdraw_prepare(scr_opponentdraw *context);
/* Original renderOpponentCar gates, preparation, ten ordered shape parts,
 * clip flags, palette choices and source state restoration. */
scr_status scr_opponentdraw_render(scr_opponentdraw *context);
/* Same controller with clampAndSetupCoordinates already performed by caller.
 * Useful when preparation belongs to a separately scheduled visibility pass.
 * Requires only quad; existing source queue records must remain valid. */
scr_status scr_opponentdraw_render_prepared(scr_opponentdraw *context);
#endif
