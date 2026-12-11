#ifndef SCR_DYNAMICS_H
#define SCR_DYNAMICS_H
#include "scr_physics.h"
#include "scr_track.h"

/* In source order: opponent collision, then possible hard-impact sample.
 * The host dispatches these through scr_audio_play after copying any dynamic
 * sample parameters from game state. No DMA register access occurs here.
 */
typedef struct { uint8_t sample[2]; uint8_t count; } scr_dynamics_events;
typedef enum {
    SCR_DYNAMICS_COUNTDOWN, SCR_DYNAMICS_OPPONENT_COLLISION,
    SCR_DYNAMICS_SUSPENSION
} scr_dynamics_operation;
scr_status scr_dynamics_run(scr_physics *physics, scr_dynamics_operation operation,
                            scr_dynamics_events *events);
scr_status scr_dynamics_steering(scr_physics *physics,scr_track_context *track);
#endif
