#ifndef SCR_PREVIEW_H
#define SCR_PREVIEW_H
#include "scr_visibility.h"
#include "scr_track.h"

typedef struct scr_preview scr_preview;
/* Private copy of complete game state, so preview preparation, bridge/RNG,
 * camera and drawing scratch never change the caller's career/race state. */
scr_preview *scr_preview_create(const uint8_t *game,size_t size,unsigned track,scr_status *status);
void scr_preview_destroy(scr_preview *preview);
scr_status scr_preview_rotate(scr_preview *preview,int direction);
const uint8_t *scr_preview_rgb(const scr_preview *preview);
const uint8_t *scr_preview_planar(const scr_preview *preview);
const uint8_t *scr_preview_background(const scr_preview *preview);
const uint8_t *scr_preview_state(const scr_preview *preview);
const scr_visibility *scr_preview_visibility(const scr_preview *preview);
unsigned scr_preview_angle(const scr_preview *preview);
/* Original renderTrackPreview and grid/segment rendering, independently
 * callable on expanded/prepared track state. The background is the decoded
 * original preview screen with its track header; only original copied region
 * is reset. No called scene/track drawing leaf is replaced by a mesh. */
scr_status scr_preview_frame(scr_visibility *visibility,scr_track_context *track,
    const uint8_t *background,size_t background_size,uint8_t *planar,size_t capacity);
#endif
