#ifndef SCR_AROS_AUDIO_H
#define SCR_AROS_AUDIO_H
#include "scr_audio.h"

typedef enum {
    SCR_AROS_AUDIO_OK = 0,
    SCR_AROS_AUDIO_BAD_ARGUMENT = -1,
    SCR_AROS_AUDIO_NO_MEMORY = -2,
    SCR_AROS_AUDIO_DEVICE_ERROR = -3,
    SCR_AROS_AUDIO_MIX_ERROR = -4,
    SCR_AROS_AUDIO_IO_ERROR = -5
} scr_aros_audio_status;

/* Initialize to {0}. One task owns open/pump/close and its Exec message port. */
typedef struct {
    void *state;
    int32_t last_error; /* OpenDevice/WaitIO or scr_status value on failure */
} scr_aros_audio;

/* Open ahi.device's default unit, version 4, with two linked requests.
 * Each signed-16 stereo block duplicates the portable mono mix in L and R.
 * buffer_frames is bounded to 128..8192; sample rate comes from mixer.
 * No IO is submitted until pump() is called.
 */
scr_aros_audio_status scr_aros_audio_open(scr_aros_audio *stream,
                                          scr_audio *mixer, uint32_t buffer_frames);
/* Nonblocking pump: CheckIO before WaitIO; at most two blocks are mixed and
 * queued per call. Call initially, then when signal_mask() is present in Wait.
 * submitted_frames may be NULL; otherwise receives newly queued frame count.
 */
scr_aros_audio_status scr_aros_audio_pump(scr_aros_audio *stream,
                                          uint32_t *submitted_frames);
uint32_t scr_aros_audio_signal_mask(const scr_aros_audio *stream);
/* Abort/wait every submitted request before closing device/freeing buffers.
 * Safe for a zero-initialized or already closed stream.
 */
void scr_aros_audio_close(scr_aros_audio *stream);
#endif
