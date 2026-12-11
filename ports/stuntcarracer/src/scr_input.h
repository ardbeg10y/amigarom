#ifndef SCR_INPUT_H
#define SCR_INPUT_H
#include <stdint.h>

enum {
    SCR_INPUT_UP = 1u, SCR_INPUT_DOWN = 2u, SCR_INPUT_LEFT = 4u,
    SCR_INPUT_RIGHT = 8u, SCR_INPUT_FIRE = 16u,
    SCR_KEYBOARD_SIZE = 128u, SCR_CONTROL_KEY_COUNT = 5u
};

typedef enum {
    SCR_KEY_IGNORED, SCR_KEY_MATRIX_CHANGED,
    SCR_KEY_TOGGLE_BOOST, SCR_KEY_WIN_RACE
} scr_key_action;

typedef struct {
    uint8_t keyboard[SCR_KEYBOARD_SIZE];
    uint8_t joystick_active_low;
    uint8_t obfuscation_cipher_index;
} scr_input;

/* Byte fields preserve the original state writes without relying on char
 * signedness. The caller supplies current game state before each update.
 * local_velocity_z is the byte read by MOVE.B carLocalVelocityZ: when binding
 * a native 16-bit local Z velocity, pass its most-significant byte.
 */
typedef struct {
    uint8_t wheel_movement_active, race_start_timer, local_velocity_z;
    uint8_t post_wreck, acceleration_state;
    uint8_t gas_input_intensity, gas_input_accumulator;
    uint8_t steering_direction, race_active;
    uint8_t gas_output_intensity, gas_output_accumulator;
} scr_player_controls;

typedef struct {
    uint8_t fuel, max_fuel, player1_lap_counter;
    uint32_t infinite_boost;
} scr_input_trainer;

void scr_input_reset(scr_input *input);
/* Original JOY1DAT/CIAA sample conversion, including active-low fire. */
uint8_t scr_input_decode_joystick(uint16_t joy1dat, uint8_t ciaa_port_a);
/* Target drivers supply active-high direction/fire bits through this helper. */
void scr_input_set_joystick(scr_input *input, uint8_t pressed);
/* Amiga rawkey: bit 7 means release. F6 and Help produce trainer actions;
 * the caller applies them to game state with scr_input_apply_trainer.
 */
scr_key_action scr_input_rawkey(scr_input *input, uint8_t rawkey);
scr_key_action scr_input_serial_key(scr_input *input, uint8_t cia_serial_byte);
void scr_input_apply_trainer(scr_key_action action, scr_input_trainer *trainer);
/* Local readControllerInput translation. Bindings retain original array order;
 * invalid rawkey indices are rejected before any state update. Returns 1 on
 * success, 0 on invalid arguments. Random-generator/network effects are caller
 * responsibilities, as described in docs/INPUT.md.
 */
int scr_input_read_local(scr_input *input, const uint8_t bindings[5],
                         uint8_t display_update_flag, uint8_t *controls);
/* processPlayerInput through the gas output writes, before updateTurboBoostSystem. */
int scr_input_process_player(uint8_t controls, scr_player_controls *player);
/* Consume one menu key or report joystick input. Keyboard lookup tables are
 * caller-supplied 128-byte views of the original uppercase/lowercase data.
 * Returns 1 with rawkey in the high byte and character in the low byte, 0 if
 * no key is pressed, or -1 for invalid arguments. Shift keys remain held.
 */
int scr_input_scan(scr_input *input, const uint8_t uppercase[128],
                    const uint8_t lowercase[128], uint16_t *key_and_character);
uint8_t scr_input_directional(uint16_t key_and_character);
#endif
