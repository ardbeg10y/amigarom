/* Source translations: Vesuri/stuntcarracer tag 1.1 (290ddb0c).
 * See docs/INPUT.md for exact coverage and original routine references.
 */
#include "scr_input.h"
#include <string.h>

void scr_input_reset(scr_input *input) {
    if (!input) return;
    memset(input, 0, sizeof(*input));
    input->joystick_active_low = UINT8_C(0xff);
}

uint8_t scr_input_decode_joystick(uint16_t joy, uint8_t cia_port) {
    unsigned changed = ((unsigned)joy >> 1) ^ joy;
    unsigned pressed = 0;
    if (changed & 0x100u) pressed |= SCR_INPUT_UP;
    if (changed & 1u) pressed |= SCR_INPUT_DOWN;
    if (joy & 0x200u) pressed |= SCR_INPUT_LEFT;
    if (joy & 2u) pressed |= SCR_INPUT_RIGHT;
    if (!(cia_port & 0x80u)) pressed |= SCR_INPUT_FIRE;
    return (uint8_t)(pressed ^ 0xffu);
}

void scr_input_set_joystick(scr_input *input, uint8_t pressed) {
    if (input) input->joystick_active_low = (uint8_t)((pressed & 0x1fu) ^ 0xffu);
}

scr_key_action scr_input_rawkey(scr_input *input, uint8_t key) {
    if (!input) return SCR_KEY_IGNORED;
    if (key == 0x55u) return SCR_KEY_TOGGLE_BOOST;
    if (key == 0x5fu) return SCR_KEY_WIN_RACE;
    if (key >= 0xf0u) return SCR_KEY_IGNORED;
    input->keyboard[key & 0x7fu] = (key & 0x80u) ? 0u : UINT8_C(0xb3);
    return SCR_KEY_MATRIX_CHANGED;
}

scr_key_action scr_input_serial_key(scr_input *input, uint8_t serial) {
    unsigned rotated = ((unsigned)serial >> 1) | ((unsigned)(serial & 1u) << 7);
    return scr_input_rawkey(input, (uint8_t)(rotated ^ 0xffu));
}

void scr_input_apply_trainer(scr_key_action action, scr_input_trainer *trainer) {
    if (!trainer) return;
    if (action == SCR_KEY_TOGGLE_BOOST) {
        if (trainer->fuel == 0) trainer->fuel = trainer->max_fuel;
        trainer->infinite_boost ^= UINT32_C(1);
    } else if (action == SCR_KEY_WIN_RACE) trainer->player1_lap_counter = 4u;
}

int scr_input_read_local(scr_input *input, const uint8_t bindings[5],
                         uint8_t display_flag, uint8_t *controls) {
    unsigned index, keys = 0, flags;
    if (!input || !bindings || !controls) return 0;
    for (index = 0; index < SCR_CONTROL_KEY_COUNT; ++index)
        if (bindings[index] >= SCR_KEYBOARD_SIZE) return 0;
    for (index = 0; index < SCR_CONTROL_KEY_COUNT; ++index)
        if (input->keyboard[bindings[index]] == 0xb3u) keys |= 1u << index;
    flags = keys;
    if (keys & 0x10u) flags |= 1u;
    if (keys & 2u) flags |= 0x10u;
    if (keys & 1u) flags = (flags | 2u) & ~1u;
    if (flags == 0) {
        input->obfuscation_cipher_index = (uint8_t)(input->obfuscation_cipher_index + 1u);
        flags = (unsigned)input->joystick_active_low ^ 0xffu;
        if (flags == 0 && !(display_flag & 0x80u) && input->keyboard[0x44] == 0xb3u)
            flags = 0x10u;
    }
    *controls = (uint8_t)(flags & 0x1fu);
    return 1;
}

int scr_input_process_player(uint8_t controls, scr_player_controls *player) {
    uint8_t direction;
    unsigned throttle;
    if (!player) return 0;
    direction = player->wheel_movement_active;
    if (direction != 0) {
        direction = player->race_start_timer;
        if (direction == 0) {
            direction = controls & 0x0cu;
            if (direction != 0) direction = direction == 4u ? UINT8_C(0xf1) : 0x0fu;
        }
    }
    player->steering_direction = direction;
    player->race_active = (uint8_t)((controls & 0x10u) ^ 0x10u);
    player->gas_output_intensity = 0;
    player->gas_output_accumulator = 0;
    if (!(player->local_velocity_z & 0x80u) && player->local_velocity_z >= 0x78u) return 1;
    if (player->race_start_timer || player->post_wreck) return 1;
    throttle = controls & 3u;
    if (throttle > 1u) {
        player->gas_output_intensity = 0x10u;
        player->gas_output_accumulator = 0xffu;
        player->acceleration_state = 0;
    } else if (throttle == 1u || (player->acceleration_state & 0x80u)) {
        player->gas_output_intensity = player->gas_input_intensity;
        player->gas_output_accumulator = player->gas_input_accumulator;
        player->acceleration_state = 0x80u;
    }
    return 1;
}

int scr_input_scan(scr_input *input, const uint8_t uppercase[128],
                    const uint8_t lowercase[128], uint16_t *result) {
    int key;
    unsigned bit;
    static const uint16_t joystick_keys[5] = {0x4c00, 0x4d00, 0x4f00, 0x4e00, 0x440d};
    if (!input || !uppercase || !lowercase || !result) return -1;
    for (key = 127; key >= 0; --key) {
        if (key == 0x60 || key == 0x61 || input->keyboard[key] != 0xb3u) continue;
        input->keyboard[key] = 0;
        *result = (uint16_t)(((unsigned)key << 8) |
            ((input->keyboard[0x60] || input->keyboard[0x61]) ? uppercase[key] : lowercase[key]));
        return 1;
    }
    for (bit = 0; bit < 5; ++bit) {
        if (!((unsigned)input->joystick_active_low & (1u << bit))) {
            *result = joystick_keys[bit];
            return 1;
        }
    }
    return 0;
}

uint8_t scr_input_directional(uint16_t key) {
    if (key & 0xffu) return 0;
    switch (key >> 8) {
    case 0x45: return 0x80u;
    case 0x4c: return 0x20u;
    case 0x4d: return 0x40u;
    case 0x4f: return 0x10u;
    case 0x4e: return 0x08u;
    default: return 0;
    }
}
