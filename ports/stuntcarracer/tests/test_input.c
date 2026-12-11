#include "scr_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static void test_joystick(void) {
    unsigned pressed, extras;
    scr_input input;
    scr_input_reset(&input);
    CHECK(input.joystick_active_low == 0xffu);
    for (pressed = 0; pressed < 32; ++pressed) {
        unsigned up = (pressed & SCR_INPUT_UP) != 0;
        unsigned down = (pressed & SCR_INPUT_DOWN) != 0;
        unsigned left = (pressed & SCR_INPUT_LEFT) != 0;
        unsigned right = (pressed & SCR_INPUT_RIGHT) != 0;
        unsigned joy = (left << 9) | ((up ^ left) << 8) | (right << 1) | (down ^ right);
        for (extras = 0; extras < 256; ++extras) {
            uint8_t cia = (uint8_t)((extras & 0x7fu) | ((pressed & SCR_INPUT_FIRE) ? 0 : 0x80u));
            CHECK(scr_input_decode_joystick((uint16_t)(joy | 0xfcfcu), cia) == (uint8_t)(pressed ^ 0xffu));
            CHECK(scr_input_decode_joystick((uint16_t)joy, cia) == (uint8_t)(pressed ^ 0xffu));
        }
        scr_input_set_joystick(&input, (uint8_t)(pressed | 0xe0u));
        CHECK(input.joystick_active_low == (uint8_t)(pressed ^ 0xffu));
    }
}

static void test_keyboard(void) {
    unsigned key;
    scr_input input;
    scr_input_trainer trainer = {0, 0x53, 0, UINT32_C(0xfffffffe)};
    scr_input_reset(&input);
    for (key = 0; key < 128; ++key) {
        scr_key_action action = scr_input_rawkey(&input, (uint8_t)key);
        if (key == 0x55) {
            CHECK(action == SCR_KEY_TOGGLE_BOOST && input.keyboard[key] == 0);
        } else if (key == 0x5f) {
            CHECK(action == SCR_KEY_WIN_RACE && input.keyboard[key] == 0);
        } else {
            CHECK(action == SCR_KEY_MATRIX_CHANGED && input.keyboard[key] == 0xb3u);
        }
    }
    for (key = 0; key < 128; ++key) {
        uint8_t old = input.keyboard[key];
        scr_key_action action = scr_input_rawkey(&input, (uint8_t)(key | 0x80u));
        if (key < 0x70u) CHECK(action == SCR_KEY_MATRIX_CHANGED && input.keyboard[key] == 0);
        else CHECK(action == SCR_KEY_IGNORED && input.keyboard[key] == old);
    }
    for (key = 0; key < 256; ++key) {
        scr_input from_raw, from_serial;
        unsigned complement = key ^ 0xffu;
        uint8_t serial = (uint8_t)((complement << 1) | (complement >> 7));
        scr_input_reset(&from_raw); scr_input_reset(&from_serial);
        CHECK(scr_input_rawkey(&from_raw, (uint8_t)key) == scr_input_serial_key(&from_serial, serial));
        CHECK(!memcmp(&from_raw, &from_serial, sizeof(from_raw)));
    }
    scr_input_apply_trainer(SCR_KEY_TOGGLE_BOOST, &trainer);
    CHECK(trainer.fuel == 0x53u && trainer.infinite_boost == UINT32_MAX);
    trainer.fuel = 7;
    scr_input_apply_trainer(SCR_KEY_TOGGLE_BOOST, &trainer);
    CHECK(trainer.fuel == 7 && trainer.infinite_boost == UINT32_C(0xfffffffe));
    scr_input_apply_trainer(SCR_KEY_WIN_RACE, &trainer);
    CHECK(trainer.player1_lap_counter == 4);
}

static void test_controller(void) {
    static const uint8_t bindings[5] = {0x20, 0x21, 0x22, 0x23, 0x24};
    static const uint8_t expected[32] = {
        0,2,18,18,4,6,22,22,8,10,26,26,12,14,30,30,
        17,18,19,18,21,22,23,22,25,26,27,26,29,30,31,30
    };
    scr_input input;
    uint8_t result, bad_bindings[5];
    unsigned keys, joy, bit;
    for (keys = 0; keys < 32; ++keys) for (joy = 0; joy < 32; ++joy) {
        scr_input_reset(&input);
        for (bit = 0; bit < 5; ++bit)
            input.keyboard[bindings[bit]] = (keys & (1u << bit)) ? 0xb3u : 0;
        scr_input_set_joystick(&input, (uint8_t)joy);
        CHECK(scr_input_read_local(&input, bindings, 0, &result));
        CHECK(result == (keys ? expected[keys] : joy));
        CHECK(input.obfuscation_cipher_index == (keys ? 0u : 1u));
    }
    scr_input_reset(&input);
    input.obfuscation_cipher_index = 0xff;
    input.keyboard[0x44] = 0xb3;
    CHECK(scr_input_read_local(&input, bindings, 0, &result) && result == 0x10u);
    CHECK(input.obfuscation_cipher_index == 0);
    CHECK(scr_input_read_local(&input, bindings, 0x80, &result) && result == 0);
    memcpy(bad_bindings, bindings, sizeof(bindings)); bad_bindings[2] = 128;
    input.obfuscation_cipher_index = 10;
    CHECK(!scr_input_read_local(&input, bad_bindings, 0, &result));
    CHECK(input.obfuscation_cipher_index == 10);
}

static void test_player(void) {
    scr_player_controls state;
    unsigned flags, speed;
    memset(&state, 0, sizeof(state));
    state.wheel_movement_active = 0xb3; state.gas_input_intensity = 9;
    state.gas_input_accumulator = 37;
    for (flags = 0; flags < 32; ++flags) {
        state.acceleration_state = 0;
        CHECK(scr_input_process_player((uint8_t)flags, &state));
        CHECK(state.steering_direction == ((flags & 12u) == 4u ? 0xf1u : (flags & 12u) ? 0x0fu : 0));
        CHECK(state.race_active == ((flags & 16u) ? 0 : 16u));
        if ((flags & 3u) == 1u) {
            CHECK(state.gas_output_intensity == 9 && state.gas_output_accumulator == 37);
            CHECK(state.acceleration_state == 0x80u);
        } else if ((flags & 3u) > 1u) {
            CHECK(state.gas_output_intensity == 16 && state.gas_output_accumulator == 255);
            CHECK(state.acceleration_state == 0);
        } else CHECK(!state.gas_output_intensity && !state.gas_output_accumulator);
    }
    for (speed = 0; speed < 256; ++speed) {
        state.local_velocity_z = (uint8_t)speed; state.acceleration_state = 0;
        CHECK(scr_input_process_player(SCR_INPUT_UP, &state));
        CHECK(state.gas_output_intensity == ((speed >= 0x78u && speed < 0x80u) ? 0u : 9u));
    }
    state.local_velocity_z = 0; state.acceleration_state = 0x80;
    CHECK(scr_input_process_player(0, &state) && state.gas_output_intensity == 9);
    state.acceleration_state = 1;
    CHECK(scr_input_process_player(0, &state) && state.gas_output_intensity == 0);
    state.race_start_timer = 0x82; state.acceleration_state = 0x80;
    CHECK(scr_input_process_player(SCR_INPUT_LEFT | SCR_INPUT_UP, &state));
    CHECK(state.steering_direction == 0x82 && state.acceleration_state == 0x80);
    CHECK(!state.gas_output_intensity && !state.gas_output_accumulator);
    state.wheel_movement_active = 0;
    CHECK(scr_input_process_player(SCR_INPUT_RIGHT, &state) && state.steering_direction == 0);
    state.race_start_timer = 0; state.post_wreck = 0x80;
    CHECK(scr_input_process_player(SCR_INPUT_UP, &state) && state.gas_output_intensity == 0);
}

static void test_menu_scan(void) {
    scr_input input;
    uint8_t uppercase[128], lowercase[128];
    uint16_t result = 0;
    unsigned i;
    for (i = 0; i < 128; ++i) { uppercase[i] = (uint8_t)(i + 1u); lowercase[i] = (uint8_t)i; }
    scr_input_reset(&input);
    input.keyboard[0x20] = 0xb3; input.keyboard[0x21] = 0xb3;
    CHECK(scr_input_scan(&input, uppercase, lowercase, &result) == 1 && result == 0x2121u);
    CHECK(input.keyboard[0x21] == 0 && input.keyboard[0x20] == 0xb3);
    input.keyboard[0x60] = 0xb3;
    CHECK(scr_input_scan(&input, uppercase, lowercase, &result) == 1 && result == 0x2021u);
    CHECK(input.keyboard[0x60] == 0xb3);
    CHECK(scr_input_scan(&input, uppercase, lowercase, &result) == 0);
    scr_input_set_joystick(&input, SCR_INPUT_UP | SCR_INPUT_FIRE);
    CHECK(scr_input_scan(&input, uppercase, lowercase, &result) == 1 && result == 0x4c00u);
    CHECK(scr_input_directional(result) == 0x20u);
    scr_input_set_joystick(&input, SCR_INPUT_FIRE);
    CHECK(scr_input_scan(&input, uppercase, lowercase, &result) == 1 && result == 0x440du);
    CHECK(scr_input_directional(result) == 0);
    CHECK(scr_input_directional(0x4500) == 0x80);
    CHECK(scr_input_directional(0x4d00) == 0x40);
    CHECK(scr_input_directional(0x4f00) == 0x10);
    CHECK(scr_input_directional(0x4e00) == 0x08);
    CHECK(scr_input_directional(0x4c41) == 0);
}

int main(void) {
    test_joystick(); test_keyboard(); test_controller(); test_player(); test_menu_scan();
    puts("Input: joystick combinations, rawkey events, controller priority, steering/throttle and menu checks passed");
    return 0;
}
