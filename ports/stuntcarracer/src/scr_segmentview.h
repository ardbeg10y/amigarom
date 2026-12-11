#ifndef SCR_SEGMENTVIEW_H
#define SCR_SEGMENTVIEW_H
#include "scr_visibility.h"
#include "scr_track.h"
scr_status scr_segmentview_setup(scr_visibility *visibility,scr_track_context *track);
scr_status scr_segmentview_transform(scr_visibility *visibility,scr_track_context *track);
#endif
