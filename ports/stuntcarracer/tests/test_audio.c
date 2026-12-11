#include "scr_audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static void put16(uint8_t *p, unsigned value) {
    p[0] = (uint8_t)(value >> 8); p[1] = (uint8_t)value;
}
static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}

static uint8_t *fixture(void) {
    uint8_t *game = calloc(SCR_DATA_SIZE, 1);
    unsigned i;
    CHECK(game);
    for (i = 0; i < SCR_AUDIO_BANK_BYTES; ++i)
        game[0xdb8u + i] = (uint8_t)(i * 13u + i / 113u);
    for (i = 0; i < SCR_AUDIO_SAMPLES; ++i) {
        uint8_t *entry = game + 0xcfca + i * 16u;
        put32(entry, 0xf4b8u + (i == 7 ? SCR_AUDIO_EFFECT_BYTES : i * 100u));
        put32(entry + 4, i == 7 ? SCR_AUDIO_ENGINE_BYTES : 100u);
        put16(entry + 8, 100u + i * 10u);
        put16(entry + 10, i + 1u);
        put16(entry + 12, i == 7 ? 0u : i % SCR_AUDIO_CHANNELS);
    }
    return game;
}

static void test_decode_and_levels(void) {
    scr_audio *audio = malloc(sizeof(*audio));
    uint8_t *game = fixture();
    static const uint16_t words[8] = {1586,793,396,198,99,49,24,12};
    static const uint32_t offsets[8] = {43310,0,1586,2378,2774,2972,3070,3118};
    uint8_t reference[SCR_AUDIO_ENGINE_BYTES], next[SCR_AUDIO_ENGINE_BYTES];
    unsigned i, level, length = SCR_AUDIO_ENGINE_BYTES;
    CHECK(audio);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 3546895u, 48000u) == SCR_OK);
    for (i = 0; i < SCR_AUDIO_BANK_BYTES; ++i)
        CHECK(audio->bank[i] == (uint8_t)(game[0xdb8u + i] ^ 0x80u));
    memcpy(reference, audio->bank + SCR_AUDIO_EFFECT_BYTES, length);
    for (level = 0; level < SCR_AUDIO_ENGINE_LEVELS; ++level) {
        const uint8_t *actual = level == 0 ? audio->bank + offsets[level] :
                                           audio->engine_downsampled + offsets[level];
        CHECK(audio->engine_words[level] == words[level]);
        CHECK(audio->engine_offsets[level] == offsets[level]);
        CHECK(memcmp(actual, reference, words[level] * 2u) == 0);
        for (i = 0; i < length / 2u; ++i) next[i] = reference[i * 2u];
        length = (length / 2u) & ~1u;
        memcpy(reference, next, length);
    }
    CHECK(audio->sample[7].length_words == 1586);
    CHECK(audio->sample[7].channel == 0);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE - 1, 3546895u, 48000u) == SCR_BAD_SIZE);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 3546895u, 0u) == SCR_BAD_ARGUMENT);
    put16(game + 0xcfca + 12, 4);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 3546895u, 48000u) == SCR_BAD_VERSION);
    put16(game + 0xcfca + 12, 0);
    put32(game + 0xcfca + 4, UINT32_MAX);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 3546895u, 48000u) == SCR_BAD_VERSION);
    free(game); free(audio);
}

static void test_pitch(void) {
    scr_engine_pitch pitch = {0,0,0,0};
    scr_engine_command command;
    unsigned accumulator;
    CHECK(scr_audio_engine_tick(&pitch, &command) == SCR_OK);
    CHECK(command.stop == 0 && command.level == 0 && command.period == 198);
    /* Check all possible accumulator words with delta=0 against a formula
     * retaining the assembly's signed word tests and level reduction.
     */
    for (accumulator = 0; accumulator < 65536u; ++accumulator) {
        uint32_t clamped = accumulator < 32768u ? accumulator : 0;
        uint32_t expected = UINT32_C(0x493e00) / (clamped + 378u);
        unsigned shifts = 0, expected_level;
        if (expected >= 0x3fffu) expected = 0x3ffeu;
        if (expected < 124u) expected = 124u;
        while (expected >= 256u) { expected >>= 1; ++shifts; }
        expected_level = shifts < 6 ? 6u - shifts : 0u;
        pitch.accumulator = (uint16_t)accumulator;
        CHECK(scr_audio_engine_tick(&pitch, &command) == SCR_OK);
        CHECK(pitch.accumulator == clamped);
        CHECK(command.level == expected_level && command.period == expected);
    }
    pitch.accumulator = 0; pitch.delta = 0xffff; pitch.game_exit = 1;
    CHECK(scr_audio_engine_tick(&pitch, &command) == SCR_OK);
    CHECK(command.stop == 1 && pitch.accumulator == 0);
    pitch.accumulator = 32767; pitch.delta = 1; pitch.game_exit = 0;
    CHECK(scr_audio_engine_tick(&pitch, &command) == SCR_OK);
    CHECK(pitch.accumulator == 0);
    pitch.accumulator = 0; pitch.delta = 0; pitch.noise = 0xff;
    CHECK(scr_audio_engine_tick(&pitch, &command) == SCR_OK);
    CHECK(command.period == 199 && command.level == 0);
    pitch.accumulator = 0; pitch.noise = 0xff;
    CHECK(scr_audio_update_engine_delta(&pitch, 1, 0, 0x7fff) == SCR_OK);
    CHECK(pitch.delta == 2 && pitch.noise == 0);
    pitch.accumulator = 0x100;
    CHECK(scr_audio_update_engine_delta(&pitch, 0, 0, 0) == SCR_OK);
    CHECK(pitch.delta == 0xfff6); /* (176 - 256) arithmetic shifted by three */
    pitch.accumulator = 0x1000;
    CHECK(scr_audio_update_engine_delta(&pitch, 0, 0, 0) == SCR_OK);
    CHECK(pitch.delta == 0xffe0); /* noncontact negative pitch slew floor */
    CHECK(scr_audio_update_engine_delta(&pitch, 1, 0, 0) == SCR_OK);
    CHECK(pitch.delta == 0xff00); /* contact negative pitch slew floor */
    pitch.accumulator = 0x100;
    CHECK(scr_audio_update_engine_delta(&pitch, 0, 1, 0) == SCR_OK);
    CHECK(pitch.delta == 0x100);
    CHECK(scr_audio_update_engine_delta(&pitch, 1, 0, 0x1200) == SCR_OK);
    {
        uint16_t positive = pitch.delta;
        CHECK(scr_audio_update_engine_delta(&pitch, 1, 0, 0xee00) == SCR_OK);
        CHECK(pitch.delta == positive); /* abs after clearing low velocity bits */
    }
}

static void test_pcm(void) {
    uint8_t *game = fixture();
    scr_audio *audio = malloc(sizeof(*audio));
    int16_t out[12];
    unsigned i;
    CHECK(audio);
    /* Equal clock and rate, period 1 -> exactly one source byte per frame. */
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 8000u, 8000u) == SCR_OK);
    audio->bank[0] = 0x80; audio->bank[1] = 0xff;
    audio->bank[2] = 0; audio->bank[3] = 0x7f;
    audio->sample[0].bank_offset = 0; audio->sample[0].length_words = 2;
    audio->sample[0].period = 1; audio->sample[0].volume = 64; audio->sample[0].channel = 1;
    CHECK(scr_audio_play(audio, 0) == SCR_OK);
    CHECK(scr_audio_mix(audio, out, 6) == SCR_OK);
    CHECK(out[0] == -32768 && out[1] == -256 && out[2] == 0 && out[3] == 32512);
    CHECK(out[4] == 0 && out[5] == 0 && audio->channel[1].active == 0);
    CHECK(scr_audio_play(audio, 0) == SCR_OK);
    audio->channel[1].loop = 1;
    CHECK(scr_audio_mix(audio, out, 12) == SCR_OK);
    for (i = 0; i < 12; ++i) CHECK(out[i] == out[i % 4u]);
    CHECK(audio->channel[1].active == 1);
    audio->channel[0] = audio->channel[1];
    CHECK(scr_audio_mix(audio, out, 4) == SCR_OK);
    CHECK(out[0] == -32768 && out[1] == -512 && out[2] == 0 && out[3] == 32767);
    audio->channel[1].period = 0;
    CHECK(scr_audio_mix(audio, out, 4) == SCR_BAD_ARGUMENT);
    scr_audio_stop(audio);
    CHECK(scr_audio_mix(audio, out, 4) == SCR_OK);
    for (i = 0; i < 4; ++i) CHECK(out[i] == 0);
    CHECK(scr_audio_play(audio, 8) == SCR_BAD_ARGUMENT);
    CHECK(scr_audio_play(audio, 7) == SCR_OK);
    {
        scr_engine_command command = {124,6,0};
        CHECK(scr_audio_select_engine(audio, &command) == SCR_OK);
        CHECK(audio->channel[0].samples == audio->engine_downsampled + 3070);
        CHECK(audio->channel[0].length_bytes == 48 && audio->channel[0].loop == 1);
        CHECK(scr_audio_mix(audio, out, 12) == SCR_OK);
        command.stop = 1;
        CHECK(scr_audio_select_engine(audio, &command) == SCR_OK);
        CHECK(audio->channel[0].active == 0);
    }
    free(audio); free(game);
}

static void test_actual_data(const char *path) {
    uint8_t *game = malloc(SCR_DATA_SIZE);
    scr_audio *audio = malloc(sizeof(*audio));
    FILE *file = fopen(path, "rb");
    int16_t pcm[1024];
    unsigned i;
    CHECK(game && audio && file);
    CHECK(fread(game, 1, SCR_DATA_SIZE, file) == SCR_DATA_SIZE);
    CHECK(fclose(file) == 0);
    CHECK(scr_audio_init(audio, game, SCR_DATA_SIZE, 3546895u, 48000u) == SCR_OK);
    for (i = 0; i < SCR_AUDIO_SAMPLES; ++i) {
        scr_audio_stop(audio);
        CHECK(scr_audio_play(audio, i) == SCR_OK);
        CHECK(scr_audio_mix(audio, pcm, 1024) == SCR_OK);
        printf("sample %u: %u words, period %u, volume %u, channel %u\n", i,
               (unsigned)audio->sample[i].length_words, (unsigned)audio->sample[i].period,
               (unsigned)audio->sample[i].volume, (unsigned)audio->sample[i].channel);
    }
    free(audio); free(game);
}

int main(int argc, char **argv) {
    test_decode_and_levels(); test_pitch(); test_pcm();
    if (argc == 2) test_actual_data(argv[1]);
    puts("Audio conversion, engine levels/pitch, bounded playback and PCM checks passed");
    return 0;
}
