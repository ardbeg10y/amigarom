#ifndef SCR_LOOP_H
#define SCR_LOOP_H
#include "scr_audio.h"
#include "scr_input.h"
#include "scr_scene.h"
#include "scr_flow.h"

typedef struct scr_practice_loop scr_practice_loop;
enum {
    SCR_LOOP_MISSING_ORIGINAL_RENDER_QUEUE=1u,
    SCR_LOOP_MISSING_RACE_TIMERS_HUD=2u,
    SCR_LOOP_MISSING_DYNAMIC_BRIDGE=4u,
    SCR_LOOP_MISSING_OPPONENT_NETWORK=8u,
    SCR_LOOP_MISSING_MENUS_SAVES=16u,
    SCR_LOOP_MISSING_NETWORK=8u,
    SCR_LOOP_MISSING_LEGACY_SAVES=16u,
    SCR_LOOP_MISSING_COLLISION_SPRITES=32u
};

/* Functional native PRACTICE PROTOTYPE: original track, spawn, input, complete
 * physics/contact and source visibility/edge/background/near/far renderer.
 * Race jobs, HUD and local restart/end decisions are connected. Competitive
 * construction enables original local AI; scr_session owns menus/career/IO.
 * Network play and legacy WHDLoad save-file compatibility remain unavailable.
 * Owns a mutable copy of recovered data; the caller's data is never changed.
 */
scr_practice_loop *scr_practice_create(const uint8_t *game,size_t size,
                                      unsigned track_index,int ntsc,scr_status *status);
/* Local race against the original AI. game contains the caller's initialized
 * career and race selection; currentPlayerID/opponentID must be valid, distinct
 * driver IDs. Unlike the isolated practice constructor, preserves league data.
 */
scr_practice_loop *scr_practice_create_race(const uint8_t *game,size_t size,
                                      unsigned track_index,int ntsc,scr_status *status);
/* Repeated sessions retain the startup asset definitions separately from
 * mutable game bytes (suspension clips bitmap dimensions during a race).
 */
scr_practice_loop *scr_practice_create_game(const uint8_t *state,const uint8_t *assets,
    size_t size,unsigned track_index,int ntsc,int competitive,scr_status *status);
void scr_practice_destroy(scr_practice_loop *loop);
scr_input *scr_practice_input(scr_practice_loop *loop);
void scr_practice_trainer_action(scr_practice_loop *loop,scr_key_action action);
scr_audio *scr_practice_audio(scr_practice_loop *loop);
const uint8_t *scr_practice_state(const scr_practice_loop *loop);
const uint8_t *scr_practice_rgb(const scr_practice_loop *loop);
/* Render the current pose without advancing simulation, race timers, input,
 * RNG or the live audio mixer. Original drawing scratch writes are isolated.
 * No sleep/VBlank/FPS gate. Paused/end panels return the retained tick frame.
 * The returned RGB pointer is owned by loop, valid until its next API call.
 * Poses still update at the simulation rate; no interpolation is implied.
 */
scr_status scr_practice_render(scr_practice_loop *loop,const uint8_t **rgb);
unsigned scr_practice_missing_features(const scr_practice_loop *loop);
unsigned scr_practice_hz(const scr_practice_loop *loop);
uint64_t scr_practice_omitted_draw_commands(const scr_practice_loop *loop);
int scr_practice_is_paused(const scr_practice_loop *loop);
scr_flow_action scr_practice_action(const scr_practice_loop *loop);
/* Source's wrapping byte catch-up counter. Includes the at-least-one update
 * behavior and signed BPL termination, rather than replacing it with max(n,1).
 */
unsigned scr_loop_source_step_count(uint8_t frames_since_display);
/* Caller supplies elapsed display/VBlank ticks at50PAL/60NTSC. Tick/audio
 * delivery is a deterministic host scheduling policy, not interrupt replay.
 */
scr_status scr_practice_advance(scr_practice_loop *loop,uint8_t elapsed_vblanks,
                                unsigned *simulation_steps);
#endif
