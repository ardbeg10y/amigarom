#ifndef SCR_OPPONENT_H
#define SCR_OPPONENT_H
#include "scr_physics.h"
#include "scr_track.h"
#include "scr_visibility.h"

typedef enum {
    SCR_OPPONENT_AI, SCR_OPPONENT_TARGET_SPEED, SCR_OPPONENT_AVOIDANCE,
    SCR_OPPONENT_ACCELERATION, SCR_OPPONENT_WHEELS, SCR_OPPONENT_COLLISION,
    SCR_OPPONENT_POSITIONING, SCR_OPPONENT_LOGIC, SCR_OPPONENT_DISTANCE,
    SCR_OPPONENT_FOOTPRINT
} scr_opponent_operation;
/* Original local opponent jobs. Network mode is rejected explicitly. LOGIC is
 * processOpponentLogic, including full suspension/AI/speed/progression callees.
 * POSITIONING generates collision forces; the existing dynamics suspension
 * job applies them on the following physics step and emits collision audio.
 */
scr_status scr_opponent_run(scr_physics *physics,scr_track_context *track,
                            scr_opponent_operation operation);
/* Original setupTrackGeometryForFrame. Uses the same original coordinate and
 * bilinear helpers as the gameplay renderer, without drawing or queue writes.
 */
scr_status scr_opponent_setup(scr_track_context *track,scr_visibility *visibility);
/* Original initializeTrackCoordinates: setup plus shared RNG wheel-height
 * initialization. Caller first sets opponent segment/progress/lateral fields.
 */
scr_status scr_opponent_initialize(scr_physics *physics,scr_track_context *track,
                                   scr_visibility *visibility);
/* Original updateOpponentVisibility, local branch, after source background. */
scr_status scr_opponent_visibility(uint8_t *game,size_t size);
#endif
