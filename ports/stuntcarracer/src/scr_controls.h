#ifndef SCR_CONTROLS_H
#define SCR_CONTROLS_H
#include "scr_data.h"
#include "scr_input.h"

/* Graphics call boundary: replay these source call arguments in the HUD
 * renderer. This event does not claim to reproduce font-renderer scratch state.
 */
typedef struct {
    uint8_t input_flags, redraw_fuel, fuel_bcd;
    uint8_t hud_controls[3], hud_digits[2];
    uint8_t hud_horizontal_offset, hud_y_offset;
} scr_controls_events;

scr_status scr_controls_fuel(uint8_t *game,size_t size,uint8_t bcd_delta,
                              uint32_t infinite_boost,scr_controls_events *events);
scr_status scr_controls_turbo(uint8_t *game,size_t size,uint32_t infinite_boost,
                               scr_controls_events *events);
/* Complete processPlayerInput state writes through updateTurboBoostSystem,
 * taking already resolved local controller flags.
 */
scr_status scr_controls_player(uint8_t *game,size_t size,uint8_t input_flags,
                                uint32_t infinite_boost,scr_controls_events *events);
/* Local readControllerInput + processPlayerInput bridge, with shared RNG,
 * original bindings/cipher state and mirrored keyboard/joystick bytes.
 * Rejects network mode rather than pretending synchronization occurred.
 */
scr_status scr_controls_poll(uint8_t *game,size_t size,scr_input *input,
                              uint32_t infinite_boost,scr_controls_events *events);
#endif
