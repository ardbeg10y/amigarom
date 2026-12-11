#ifndef SCR_SOURCEFRAME_H
#define SCR_SOURCEFRAME_H
#include "scr_visibility.h"
#include "scr_track.h"

/* processGameFrame .continueSetup through drawTrackLines. Requires expanded
 * track, farview generated geometry and original prepared player/camera state.
 * Networking and the source collision/cockpit tail are outside this boundary.
 */
scr_status scr_sourceframe_produce(scr_visibility *visibility,scr_track_context *track);
/* Original background -> far -> near order, including opponent dispatch and
 * shared mutable edge allocation. Requires loaded original mountain tables.
 */
scr_status scr_sourceframe_draw(scr_visibility *visibility,uint8_t *planar,size_t capacity,size_t *pixels);
scr_status scr_sourceframe_render(scr_visibility *visibility,scr_track_context *track,
                                   uint8_t *planar,size_t capacity,size_t *pixels);
#endif
