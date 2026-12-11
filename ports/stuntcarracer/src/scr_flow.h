#ifndef SCR_FLOW_H
#define SCR_FLOW_H
#include "scr_data.h"

typedef enum { SCR_FLOW_CONTINUE, SCR_FLOW_RESTART, SCR_FLOW_GAME_OVER,
               SCR_FLOW_RETURN_TO_MENU } scr_flow_action;
typedef struct {
    scr_flow_action action;
    uint8_t restart_segment, existing_hole, show_player2_icon;
} scr_flow_result;

/* Local/practice mainGameLoop decisions after its once-per-display jobs.
 * Native presentation replaces swapDisplayBuffers; its toggle byte is kept.
 * Blocking menus, fades, pause and hardware/audio calls are caller boundaries.
 */
scr_status scr_flow_after_display(uint8_t *game,size_t size,int escape_pressed,
                                  scr_flow_result *result);
#endif
