#ifndef SCR_RACE_H
#define SCR_RACE_H
#include "scr_data.h"
#define SCR_RACE_MAX_EVENTS 64u
typedef enum {
    SCR_RACE_CHARACTER, SCR_RACE_DIGIT, SCR_RACE_LAP_TIME,
    SCR_RACE_CAR_ICON, SCR_RACE_MESSAGE, SCR_RACE_EXISTING_HOLE,
    SCR_RACE_NEW_HOLE, SCR_RACE_SAMPLE, SCR_RACE_DAMAGE_FEEDBACK
} scr_race_event_kind;
typedef struct {
    scr_race_event_kind kind;
    uint8_t d0,d1,d2;
    uint8_t horizontal_offset,y_offset,cursor_column,cursor_row;
    uint8_t transparency,rendering_index,text_control_state;
} scr_race_event;
enum { SCR_RACE_GAP_FONT_PIXELS=1u, SCR_RACE_GAP_DAMAGE_PIXEL_FEEDBACK=2u };
typedef struct {
    unsigned count,gaps;
    scr_race_event event[SCR_RACE_MAX_EVENTS];
} scr_race_events;
typedef struct {
    uint8_t *data;size_t size;uint8_t frame_multiplier,timestep;
    scr_status fault;
} scr_race;
scr_status scr_race_init(scr_race *race,uint8_t *game,size_t size,int ntsc);
/* Original once-per-display scheduler; not a per-physics-substep operation. */
scr_status scr_race_frame(scr_race *race,scr_race_events *events);
/* Damage timers/force averaging/hole/audio branches. DAMAGE_FEEDBACK explicitly
 * reports the original pixel-dependent updateDamageBarHUD boundary.
 */
scr_status scr_race_damage(scr_race *race,scr_race_events *events);
typedef scr_status (*scr_race_damage_feedback)(void *context);
/* Invoke pixel/RNG feedback synchronously before subsequent damage decisions.
 * The original event-only entry remains useful to callers with explicit gaps. */
scr_status scr_race_damage_rendered(scr_race *race,scr_race_events *events,
                                    scr_race_damage_feedback feedback,void *context);
scr_status scr_race_update_lap(scr_race *race,unsigned player,scr_race_events *events);
scr_status scr_race_increment_timer(scr_race *race,unsigned player,uint8_t bcd_delta,scr_race_events *events);
scr_status scr_race_check_lap(scr_race *race,unsigned player,scr_race_events *events);
scr_status scr_race_check_completion(scr_race *race,scr_race_events *events);
scr_status scr_race_blink(scr_race *race,scr_race_events *events);
#endif
