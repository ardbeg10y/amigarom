/* Real AROS ahi.device backend. Header/API checks can be performed against an
 * existing AROS SDK; PPC64 ABI and runtime remain unvalidated without that SDK.
 */
#include "scr_aros_audio.h"
#ifndef __AROS__
#error "scr_aros_audio.c requires an AROS SDK"
#endif
#include <devices/ahi.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <proto/exec.h>

_Static_assert(sizeof(WORD) == sizeof(int16_t), "AHI S16 words must be 16-bit");
_Static_assert(sizeof(ULONG) == 4, "Exec byte lengths use 32-bit ULONG");

typedef struct {
    struct MsgPort *port;
    struct AHIRequest *request[2];
    int16_t *stereo[2];
    int16_t *mono;
    scr_audio *mixer;
    uint32_t frames;
    uint8_t pending[2];
    uint8_t next;
    uint8_t tail;
    uint8_t opened;
} scr_aros_audio_state;

void scr_aros_audio_close(scr_aros_audio *stream) {
    scr_aros_audio_state *state;
    unsigned index;
    if (!stream || !stream->state) return;
    state = stream->state;
    /* AbortIO may make another linked request runnable. Keep all requests and
     * buffers alive until every previously submitted request has been waited.
     */
    for (index = 0; index < 2; ++index) {
        if (!state->pending[index]) continue;
        if (!CheckIO((struct IORequest *)state->request[index]))
            AbortIO((struct IORequest *)state->request[index]);
        (void)WaitIO((struct IORequest *)state->request[index]);
        state->pending[index] = 0;
    }
    if (state->opened) CloseDevice((struct IORequest *)state->request[0]);
    for (index = 0; index < 2; ++index) {
        if (state->request[index]) DeleteIORequest((struct IORequest *)state->request[index]);
        if (state->stereo[index]) FreeVec(state->stereo[index]);
    }
    if (state->mono) FreeVec(state->mono);
    if (state->port) DeleteMsgPort(state->port);
    FreeVec(state);
    stream->state = NULL;
}

scr_aros_audio_status scr_aros_audio_open(scr_aros_audio *stream,
                                          scr_audio *mixer, uint32_t frames) {
    scr_aros_audio_state *state;
    unsigned index;
    LONG error;
    if (!stream || !mixer || stream->state || frames < 128u || frames > 8192u ||
        mixer->output_rate < 8000u || mixer->output_rate > 384000u)
        return SCR_AROS_AUDIO_BAD_ARGUMENT;
    stream->last_error = 0;
    state = AllocVec((ULONG)sizeof(*state), MEMF_PUBLIC | MEMF_CLEAR);
    if (!state) return SCR_AROS_AUDIO_NO_MEMORY;
    stream->state = state;
    state->mixer = mixer; state->frames = frames;
    state->port = CreateMsgPort();
    if (!state->port) goto allocation_failed;
    for (index = 0; index < 2; ++index) {
        state->request[index] = (struct AHIRequest *)CreateIORequest(state->port,
                                                                  sizeof(struct AHIRequest));
        state->stereo[index] = AllocVec((ULONG)(frames * 2u * sizeof(int16_t)), MEMF_PUBLIC);
        if (!state->request[index] || !state->stereo[index]) goto allocation_failed;
    }
    state->mono = AllocVec((ULONG)(frames * sizeof(int16_t)), MEMF_PUBLIC);
    if (!state->mono) goto allocation_failed;
    state->request[0]->ahir_Version = 4;
    error = OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                       (struct IORequest *)state->request[0], 0);
    if (error != 0) {
        stream->last_error = (int32_t)error;
        scr_aros_audio_close(stream);
        return SCR_AROS_AUDIO_DEVICE_ERROR;
    }
    state->opened = 1;
    /* AHI requires a copy of the opened request for double buffering. Both
     * structures were allocated with CreateIORequest, and share the reply port.
     */
    CopyMem(state->request[0], state->request[1], sizeof(struct AHIRequest));
    return SCR_AROS_AUDIO_OK;
allocation_failed:
    scr_aros_audio_close(stream);
    return SCR_AROS_AUDIO_NO_MEMORY;
}

uint32_t scr_aros_audio_signal_mask(const scr_aros_audio *stream) {
    const scr_aros_audio_state *state;
    if (!stream || !stream->state) return 0;
    state = stream->state;
    return UINT32_C(1) << state->port->mp_SigBit;
}

scr_aros_audio_status scr_aros_audio_pump(scr_aros_audio *stream,
                                          uint32_t *submitted_frames) {
    scr_aros_audio_state *state;
    unsigned index, queued;
    if (submitted_frames) *submitted_frames = 0;
    if (!stream || !stream->state) return SCR_AROS_AUDIO_BAD_ARGUMENT;
    state = stream->state;
    /* Consume only completed replies. WaitIO cannot block after CheckIO says
     * this specific request is complete, and removes its reply from the port.
     */
    for (index = 0; index < 2; ++index) {
        LONG error;
        if (!state->pending[index] || !CheckIO((struct IORequest *)state->request[index]))
            continue;
        error = WaitIO((struct IORequest *)state->request[index]);
        state->pending[index] = 0;
        if (error != 0) {
            stream->last_error = (int32_t)error;
            return SCR_AROS_AUDIO_IO_ERROR;
        }
    }
    for (queued = 0; queued < 2; ++queued) {
        struct AHIRequest *request;
        scr_status mixed;
        uint32_t frame;
        index = state->next;
        if (state->pending[index]) break;
        mixed = scr_audio_mix(state->mixer, state->mono, state->frames);
        if (mixed != SCR_OK) {
            stream->last_error = (int32_t)mixed;
            return SCR_AROS_AUDIO_MIX_ERROR;
        }
        for (frame = 0; frame < state->frames; ++frame) {
            state->stereo[index][frame * 2u] = state->mono[frame];
            state->stereo[index][frame * 2u + 1u] = state->mono[frame];
        }
        request = state->request[index];
        request->ahir_Std.io_Command = CMD_WRITE;
        request->ahir_Std.io_Data = state->stereo[index];
        request->ahir_Std.io_Length = (ULONG)(state->frames * 2u * sizeof(int16_t));
        request->ahir_Std.io_Offset = 0;
        request->ahir_Frequency = (ULONG)state->mixer->output_rate;
        request->ahir_Type = AHIST_S16S;
        request->ahir_Volume = 0x10000;
        request->ahir_Position = 0x8000;
        request->ahir_Link = state->pending[state->tail] ? state->request[state->tail] : NULL;
        SendIO((struct IORequest *)request);
        state->pending[index] = 1;
        state->tail = (uint8_t)index;
        state->next = (uint8_t)(index ^ 1u);
        if (submitted_frames) *submitted_frames += state->frames;
    }
    return SCR_AROS_AUDIO_OK;
}
