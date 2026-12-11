/* Translated source operations: Vesuri/stuntcarracer tag 1.1, original game
 * Geoff Crammond / Microstyle. Host PCM playback is new code, not a translation
 * of Paula's bus, filter or interrupt timing. See docs/AUDIO.md.
 */
#include "scr_audio.h"
#include <string.h>

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static void make_engine_levels(scr_audio *audio) {
    const uint8_t *source = audio->bank + SCR_AUDIO_EFFECT_BYTES;
    uint32_t cursor = 0;
    uint16_t count = SCR_AUDIO_ENGINE_BYTES;
    unsigned level;
    audio->engine_offsets[0] = SCR_AUDIO_EFFECT_BYTES;
    audio->engine_words[0] = SCR_AUDIO_ENGINE_BYTES / 2u;
    for (level = 1; level < SCR_AUDIO_ENGINE_LEVELS; ++level) {
        uint32_t begin = cursor;
        unsigned i;
        count = (uint16_t)(count >> 1);
        audio->engine_offsets[level] = begin;
        /* Like generateEngineSamples: copy count bytes, then round the
         * destination pointer down to an even address. Odd tail bytes are
         * overwritten by the next level; count itself is NOT rounded down.
         */
        for (i = 0; i < count; ++i)
            audio->engine_downsampled[cursor++] = source[i * 2u];
        cursor &= ~UINT32_C(1);
        audio->engine_words[level] = (uint16_t)((cursor - begin) / 2u);
        source = audio->engine_downsampled + begin;
    }
}

scr_status scr_audio_init(scr_audio *audio, const uint8_t *game, size_t size,
                          uint32_t clock, uint32_t rate) {
    uint32_t first_address, first_offset;
    unsigned i;
    if (!audio || !game || clock == 0 || clock > 10000000u ||
        rate < 8000u || rate > 384000u) return SCR_BAD_ARGUMENT;
    if (size < SCR_DATA_SIZE) return SCR_BAD_SIZE;
    first_address = be32(game + 0xcfca);
    if (first_address < 0xe700u) return SCR_BAD_VERSION;
    first_offset = first_address - 0xe700u;
    if (first_offset > size || SCR_AUDIO_BANK_BYTES > size - first_offset)
        return SCR_BAD_VERSION;
    memset(audio, 0, sizeof(*audio));
    audio->clock_hz = clock;
    audio->output_rate = rate;
    for (i = 0; i < SCR_AUDIO_SAMPLES; ++i) {
        const uint8_t *entry = game + 0xcfca + i * 16u;
        uint32_t address = be32(entry);
        uint32_t length = be32(entry + 4);
        scr_audio_sample *sample = &audio->sample[i];
        if (address < first_address) return SCR_BAD_VERSION;
        sample->bank_offset = address - first_address;
        sample->length_words = (uint16_t)((length >> 1) & 0xffffu);
        sample->period = be16(entry + 8);
        sample->volume = be16(entry + 10);
        sample->channel = be16(entry + 12);
        if (sample->bank_offset > SCR_AUDIO_BANK_BYTES ||
            length > SCR_AUDIO_BANK_BYTES - sample->bank_offset ||
            length == 0 || length > 131070u ||
            sample->length_words == 0 || sample->channel >= SCR_AUDIO_CHANNELS ||
            sample->period == 0 || sample->volume > 64u) return SCR_BAD_VERSION;
    }
    /* begin copies effects and original engine data to ChipBSS; initialize's
     * eorSamplesLoop converts all of them to Paula's signed sample format.
     */
    for (i = 0; i < SCR_AUDIO_BANK_BYTES; ++i)
        audio->bank[i] = game[first_offset + i] ^ 0x80u;
    make_engine_levels(audio);
    audio->sample[7].bank_offset = SCR_AUDIO_EFFECT_BYTES;
    audio->sample[7].length_words = audio->engine_words[0];
    return SCR_OK;
}

scr_status scr_audio_engine_tick(scr_engine_pitch *pitch, scr_engine_command *command) {
    uint16_t next, divisor, period;
    uint32_t quotient;
    int level = 6;
    if (!pitch || !command) return SCR_BAD_ARGUMENT;
    command->period = 0; command->level = 0; command->stop = 0;
    next = (uint16_t)((uint32_t)pitch->accumulator + pitch->delta);
    if ((next & 0x8000u) != 0) {
        if (pitch->game_exit != 0) { command->stop = 1; return SCR_OK; }
        next = 0;
    }
    pitch->accumulator = next;
    divisor = (uint16_t)((uint32_t)next + 0x17au);
    /* next is nonnegative signed 16-bit; the addition cannot yield zero. */
    quotient = UINT32_C(0x493e00) / divisor;
    period = (uint16_t)quotient;
    if (period >= 0x3fffu) period = 0x3ffeu;
    period = (uint16_t)(period | pitch->noise); /* OR.B only changes low byte */
    if ((period & 0x8000u) != 0 || period < 0x7cu) period = 0x7cu;
    while (period >= 0x100u) {
        period = (uint16_t)(period >> 1);
        --level;
        if (level < 0) level = 0;
    }
    command->period = period;
    command->level = (uint8_t)level;
    return SCR_OK;
}

static int32_t signed_word(uint16_t value) {
    return value < 0x8000u ? (int32_t)value : (int32_t)value - 65536;
}

static uint16_t arithmetic_shift_word3(uint16_t value) {
    uint16_t result = (uint16_t)(value >> 3);
    if (value & 0x8000u) result = (uint16_t)(result | 0xe000u);
    return result;
}

scr_status scr_audio_update_engine_delta(scr_engine_pitch *pitch,
                                         uint8_t wheel_movement,
                                         uint8_t input_flags,
                                         uint16_t local_velocity_z) {
    uint16_t value;
    uint8_t high, low;
    if (!pitch) return SCR_BAD_ARGUMENT;
    if (!wheel_movement) value = (input_flags & 3u) ? 0x9000u : 0u;
    else {
        value = (uint16_t)(local_velocity_z & 0xfff0u);
        if (value & 0x8000u) value = (uint16_t)(0u - (uint32_t)value);
    }
    value = (uint16_t)((uint32_t)value + 0x580u);
    value = (uint16_t)(value >> 3);
    if (signed_word(pitch->accumulator) < 0xc0) value = 2;
    else value = arithmetic_shift_word3((uint16_t)((uint32_t)value - pitch->accumulator));
    high = (uint8_t)(value >> 8);
    low = (uint8_t)value;
    /* MOVE.B enginePitchDelta reads the HIGH byte on the 68k. Preserve the
     * low-byte residual only on the source's explicit 0xff cases.
     */
    if (high != 0 && high < 0x80u) value = 0x100u;
    else if (high >= 0x80u) {
        if (wheel_movement) {
            if (high != 0xffu) value = 0xff00u;
        } else if (high != 0xffu || low < 0xe0u) value = 0xffe0u;
    }
    pitch->delta = value;
    pitch->noise = 0;
    return SCR_OK;
}

scr_status scr_audio_play(scr_audio *audio, unsigned index) {
    scr_audio_sample *sample;
    scr_audio_channel *channel;
    uint32_t bytes;
    if (!audio || index >= SCR_AUDIO_SAMPLES) return SCR_BAD_ARGUMENT;
    sample = &audio->sample[index];
    bytes = (uint32_t)sample->length_words * 2u;
    if (sample->channel >= SCR_AUDIO_CHANNELS || sample->period == 0 ||
        sample->volume > 64u || bytes == 0 ||
        sample->bank_offset > SCR_AUDIO_BANK_BYTES ||
        bytes > SCR_AUDIO_BANK_BYTES - sample->bank_offset)
        return SCR_BAD_ARGUMENT;
    channel = &audio->channel[sample->channel];
    channel->samples = audio->bank + sample->bank_offset;
    channel->length_bytes = bytes;
    channel->period = sample->period;
    channel->volume = sample->volume;
    channel->position_q32 = 0;
    channel->active = 1;
    channel->loop = (uint8_t)(index == 7);
    return SCR_OK;
}

void scr_audio_stop(scr_audio *audio) {
    unsigned channel;
    if (!audio) return;
    for (channel = 0; channel < SCR_AUDIO_CHANNELS; ++channel)
        audio->channel[channel].active = 0;
}

scr_status scr_audio_select_engine(scr_audio *audio, const scr_engine_command *command) {
    scr_audio_channel *channel;
    uint64_t end;
    if (!audio || !command) return SCR_BAD_ARGUMENT;
    channel = &audio->channel[0];
    if (command->stop) { channel->active = 0; return SCR_OK; }
    if (command->level >= SCR_AUDIO_ENGINE_LEVELS || command->period == 0)
        return SCR_BAD_ARGUMENT;
    if (command->level == 0)
        channel->samples = audio->bank + audio->engine_offsets[0];
    else
        channel->samples = audio->engine_downsampled + audio->engine_offsets[command->level];
    channel->length_bytes = (uint32_t)audio->engine_words[command->level] * 2u;
    if (channel->length_bytes == 0) return SCR_BAD_ARGUMENT;
    channel->period = command->period;
    channel->volume = audio->sample[7].volume;
    channel->loop = 1;
    /* Position preservation is a host choice; actual Paula changes the reload
     * registers and therefore adopts the new bank at a DMA reload boundary.
     */
    end = (uint64_t)channel->length_bytes << 32;
    channel->position_q32 %= end;
    return SCR_OK;
}

scr_status scr_audio_mix(scr_audio *audio, int16_t *mono, size_t frames) {
    size_t frame;
    unsigned index;
    if (!audio || !mono || audio->clock_hz == 0 || audio->clock_hz > 10000000u ||
        audio->output_rate < 8000u || audio->output_rate > 384000u)
        return SCR_BAD_ARGUMENT;
    /* Validate active channel state once, before any sample output is changed. */
    for (index = 0; index < SCR_AUDIO_CHANNELS; ++index) {
        const scr_audio_channel *channel = &audio->channel[index];
        if (channel->active && (!channel->samples || !channel->length_bytes ||
            channel->length_bytes > 131070u || channel->period == 0 ||
            channel->volume > 64u)) return SCR_BAD_ARGUMENT;
    }
    for (frame = 0; frame < frames; ++frame) {
        int32_t mixed = 0;
        for (index = 0; index < SCR_AUDIO_CHANNELS; ++index) {
            scr_audio_channel *channel = &audio->channel[index];
            uint64_t end, step;
            unsigned raw;
            int sample;
            if (!channel->active) continue;
            end = (uint64_t)channel->length_bytes << 32;
            if (channel->position_q32 >= end) {
                if (!channel->loop) { channel->active = 0; continue; }
                channel->position_q32 %= end;
            }
            raw = channel->samples[channel->position_q32 >> 32];
            sample = raw < 128u ? (int)raw : (int)raw - 256;
            mixed += sample * (int)channel->volume * 4;
            step = ((uint64_t)audio->clock_hz << 32) /
                   ((uint64_t)channel->period * audio->output_rate);
            channel->position_q32 += step;
            if (channel->position_q32 >= end) {
                if (channel->loop) channel->position_q32 %= end;
                else channel->active = 0;
            }
        }
        if (mixed > 32767) mixed = 32767;
        if (mixed < -32768) mixed = -32768;
        mono[frame] = (int16_t)mixed;
    }
    return SCR_OK;
}
