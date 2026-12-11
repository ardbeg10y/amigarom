#ifndef SCR_CONTACT_H
#define SCR_CONTACT_H
#include "scr_physics.h"
#include "scr_track.h"

typedef enum {
    SCR_CONTACT_WHEEL_SPEED,
    SCR_CONTACT_BILINEAR,
    SCR_CONTACT_SUSPENSION_GRAPHICS,
    SCR_CONTACT_LATERAL_BOUNCE,
    SCR_CONTACT_CAMERA_TRANSFORM,
    SCR_CONTACT_ROAD_BOUNDARIES,
    SCR_CONTACT_CAMERA_LATERAL_OFFSET
} scr_contact_operation;

/* Exact individual source routines operating on original big-endian state.
 * Suspension graphics updates sprite/object parameters, not native OS objects.
 */
scr_status scr_contact_run(scr_physics *physics, scr_contact_operation operation);
/* Computes the three actual wheel heights from the expanded track tables.
 * Track configuration, segment transitions, bilinear interpolation, lateral
 * bounce and source low-speed smoothing are included. Expand a real track and
 * supply the player's segment/road coordinates and wheel corners first.
 * This is not the separate suspension force/damage/countdown update.
 */
scr_status scr_contact_update_heights(scr_track_context *track);
/* Original applyTrackSegmentGeometry, including straight/diagonal/curved
 * road coordinate calculation. Set currentSegmentIndex and camera transform
 * first. Integer lookup tables, not a replacement floating-point road model.
 */
scr_status scr_contact_apply_geometry(scr_track_context *track);

#define SCR_CONTACT_MAX_EVENTS 65u
typedef enum {
    SCR_CONTACT_EVENT_SAMPLE,
    SCR_CONTACT_EVENT_SPARK,
    SCR_CONTACT_EVENT_GRAPHIC,
    SCR_CONTACT_EVENT_MASKED_OBJECT
} scr_contact_event_kind;
typedef struct { uint8_t kind,value;uint16_t x,y; } scr_contact_event;
typedef struct { scr_contact_event command[SCR_CONTACT_MAX_EVENTS];uint8_t count; } scr_contact_events;
typedef enum {SCR_CONTACT_COLLISION_GROUND,SCR_CONTACT_COLLISION_EDGE} scr_contact_collision_operation;
/* Exact physical particle/RNG/cooldown state; render/audio leaf calls are
 * ordered commands. SPARK coordinates are viewport-relative; its right pixels
 * wrap within the same 16-pixel word: (x&~15)|((x+1)&15). GRAPHIC is the
 * original full-frame x/y and value is an object index. MASKED_OBJECT snapshots
 * that object's original graphicsRenderingParameters x/y at emission.
 * The caller must dispatch commands; emitting them does not render/play them.
 * Each call resets events->count. No original drawing routine is skipped
 * silently as if it had already rendered a frame.
 */
scr_status scr_contact_collision_run(scr_physics *physics,
                                      scr_contact_collision_operation operation,
                                      scr_contact_events *events);
scr_status scr_contact_chain(scr_physics *physics,scr_contact_events *events);
#endif
