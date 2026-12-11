#ifndef SCR_BRIDGE_H
#define SCR_BRIDGE_H
#include "scr_track.h"

/* Source animateDrawBridge. Optional original-format generated vertex buffer
 * replaces its relocated BSS pointer; native meshes rebuild from the modified
 * profile instead. changed reports profile writes, even when the phase repeats.
 */
scr_status scr_bridge_update(scr_track_context *track, unsigned frame_multiplier, uint8_t *generated_vertices,
                             size_t capacity, int *changed);
#endif
