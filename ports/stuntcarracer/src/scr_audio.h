#ifndef SCR_AUDIO_H
#define SCR_AUDIO_H
#include "scr_data.h"

#define SCR_AUDIO_CHANNELS 4u
#define SCR_AUDIO_SAMPLES 8u
#define SCR_AUDIO_BANK_BYTES 46482u
#define SCR_AUDIO_EFFECT_BYTES 43310u
#define SCR_AUDIO_ENGINE_BYTES 3172u
#define SCR_AUDIO_ENGINE_LEVELS 8u
#define SCR_AUDIO_DOWNSAMPLED_BYTES 3200u

typedef struct {
    uint32_t bank_offset;
    uint16_t length_words;
    uint16_t period;
    uint16_t volume;
    uint16_t channel;
} scr_audio_sample;

typedef struct {
    const uint8_t *samples; /* native pointer into owned, converted sample bank */
    uint32_t length_bytes;
    uint16_t period;
    uint16_t volume;
    uint64_t position_q32;
    uint8_t active;
    uint8_t loop;
} scr_audio_channel;

typedef struct {
    uint8_t bank[SCR_AUDIO_BANK_BYTES];
    uint8_t engine_downsampled[SCR_AUDIO_DOWNSAMPLED_BYTES];
    uint32_t engine_offsets[SCR_AUDIO_ENGINE_LEVELS];
    uint16_t engine_words[SCR_AUDIO_ENGINE_LEVELS];
    scr_audio_sample sample[SCR_AUDIO_SAMPLES];
    scr_audio_channel channel[SCR_AUDIO_CHANNELS];
    uint32_t clock_hz;
    uint32_t output_rate;
} scr_audio;

typedef struct {
    uint16_t accumulator; /* raw wrapping 68k word */
    uint16_t delta;       /* raw wrapping 68k word */
    uint8_t noise;
    uint8_t game_exit;
} scr_engine_pitch;

typedef struct {
    uint16_t period;
    uint8_t level;
    uint8_t stop;
} scr_engine_command;

/* Read original game-data addresses as integer offsets from original 0xe700.
 * Does not modify game data. Builds the exact original engine sample levels.
 */
scr_status scr_audio_init(scr_audio *audio, const uint8_t *game, size_t size,
                          uint32_t sample_clock_hz, uint32_t output_rate);
/* Translate verticalBlank's pitch-only section. State/command are distinct.
 * The generated command does not itself emulate Paula register timing.
 */
scr_status scr_audio_engine_tick(scr_engine_pitch *pitch, scr_engine_command *command);
/* Translate updateEngineAudioPitch's delta/noise writes. The original also
 * advances the game's RNG before clearing noise; the caller must advance that
 * shared RNG separately when replay fidelity requires identical random state.
 */
scr_status scr_audio_update_engine_delta(scr_engine_pitch *pitch,
                                         uint8_t wheel_movement,
                                         uint8_t input_flags,
                                         uint16_t local_velocity_z);
/* Select one of the eight sampleParameterTable descriptors; sample 7 loops.
 * Parameters may be adjusted in audio->sample before starting (e.g. impact
 * volume and grind period). The caller chooses when game events invoke this.
 */
scr_status scr_audio_play(scr_audio *audio, unsigned sample_index);
void scr_audio_stop(scr_audio *audio);
/* Host presentation: change channel 0 to the selected engine bank/period.
 * Applied immediately, not on a cycle-exact Paula DMA reload boundary.
 */
scr_status scr_audio_select_engine(scr_audio *audio, const scr_engine_command *command);
/* New host-side mono PCM renderer: nearest neighbor, integer phase, clipped
 * signed 16-bit output. No filters, DMA interrupts or analog effects emulated.
 */
scr_status scr_audio_mix(scr_audio *audio, int16_t *mono, size_t frames);
#endif
