#ifndef SCR_SIMULATION_H
#define SCR_SIMULATION_H
#include "scr_contact.h"
#include "scr_dynamics.h"

typedef struct {
    scr_physics physics;
    scr_track_context track;
    unsigned last_stage;
} scr_simulation;

scr_status scr_simulation_init(scr_simulation *simulation,uint8_t *game,size_t size,int ntsc);
/* Complete updateGamePhysics call order, including the frameProcessingFlag
 * gate. Requires expanded track/contact/camera state just as the source does.
 * Emits playSample events; a caller dispatches those through the audio layer.
 */
scr_status scr_simulation_physics(scr_simulation *simulation,scr_dynamics_events *events);
/* Original initializePlayerAtSegment, including backward search for a valid
 * spawn, complete physics call, lateral offset and chain/start state.
 */
scr_status scr_simulation_spawn(scr_simulation *simulation,uint8_t segment,
                                scr_dynamics_events *events);
/* Practice-mode processGameFrame state preparation. Original camera/grid,
 * contact geometry, road boundaries and progression are translated; opponent
 * logic/network and the original graphics queue are outside this function.
 */
scr_status scr_simulation_prepare_frame(scr_simulation *simulation);
/* processGameFrame's two original local-opponent branch points. The callback
 * runs after player geometry on-grid, or before restoring prior view fields
 * off-grid. The old practice entry rejects a competitive frame without it.
 */
typedef scr_status (*scr_simulation_opponent_frame)(void *context,int off_grid);
scr_status scr_simulation_prepare_local_frame(scr_simulation *simulation,
    scr_simulation_opponent_frame opponent,void *context);
#endif
