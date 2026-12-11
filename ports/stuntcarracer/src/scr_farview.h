#ifndef SCR_FARVIEW_H
#define SCR_FARVIEW_H
#include "scr_visibility.h"
#include "scr_track.h"

/* Original segmentDataWritePointer becomes this virtual base plus byte count.
 * segment_data[] entries themselves are zero-based segment_geometry offsets.
 * Pointer51 shares the original contiguous bridge pointer table. */
#define SCR_FARVIEW_GEOMETRY_BASE UINT32_C(0x20000)
scr_status scr_farview_initialize_depth(scr_visibility *visibility);
scr_status scr_farview_generate(scr_visibility *visibility,scr_track_context *track);
/* Original transformCoordinates: consumes generated native records, writes
 * source coordinate/height/barrier tables and the native segment render buffer.
 * Caller supplies the original prepared camera and previous-extrema state. */
scr_status scr_farview_transform(scr_visibility *visibility);
/* Direct original perspective leaves. Inputs are word bit patterns. */
scr_status scr_farview_project_x(scr_visibility *visibility,uint16_t index,
                                  uint16_t x,uint16_t depth);
scr_status scr_farview_project_y(scr_visibility *visibility,uint16_t index,
                                  uint16_t height,uint16_t depth);
#endif
