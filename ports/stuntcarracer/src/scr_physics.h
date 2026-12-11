#ifndef SCR_PHYSICS_H
#define SCR_PHYSICS_H
#include "scr_data.h"

/* Existing game-state fields retain their original big-endian byte layout.
 * The pointer is native; all offsets and arithmetic stored in data are guest
 * values. No 68k address is ever dereferenced as a native pointer.
 */
typedef struct {
    uint8_t *data;
    size_t size;
    uint8_t frame_multiplier;
    uint8_t timestep;
} scr_physics;

typedef enum {
    SCR_PHYSICS_VELOCITY, SCR_PHYSICS_ANGULAR_VELOCITY,
    SCR_PHYSICS_WORLD_POSITION, SCR_PHYSICS_DAMPING,
    SCR_PHYSICS_WHEEL_CORNERS, SCR_PHYSICS_MATRICES,
    SCR_PHYSICS_EXPECTED_HEIGHTS, SCR_PHYSICS_ORIENTATION,
    SCR_PHYSICS_COLLISION_DRAG, SCR_PHYSICS_SPRING_FORCES,
    SCR_PHYSICS_WORLD_TO_LOCAL, SCR_PHYSICS_VIEW_ANGLES,
    SCR_PHYSICS_SECONDARY_COORDINATES, SCR_PHYSICS_TERTIARY_COORDINATES
} scr_physics_operation;

scr_status scr_physics_init(scr_physics *physics, uint8_t *data, size_t size, int ntsc);
/* These are translated individual routines, not a complete simulation step.
 * Track contact, steering, race state and opponent inputs must be supplied.
 */
scr_status scr_physics_run(scr_physics *physics, scr_physics_operation operation);
/* Table-based original trig; angle is a wrapping 16-bit turn. */
scr_status scr_physics_trig(const scr_physics *physics, uint16_t angle,
                            int cosine, uint16_t *result);
/* Shared original RNG, including its five overlapping seed bytes. Use this
 * same state for audio/input call sites; independent subsystem RNGs diverge.
 */
scr_status scr_physics_random(scr_physics *physics, uint16_t *result);
#endif
