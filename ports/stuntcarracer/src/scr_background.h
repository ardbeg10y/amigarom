#ifndef SCR_BACKGROUND_H
#define SCR_BACKGROUND_H
#include "scr_visibility.h"

/* Source leaves, including mutable coordinate scratch, queue slots and edge
 * allocation. Caller performs the original frame's queue-offset save/restore.
 * Mountain tables must first be loaded with scr_mountains_load. */
scr_status scr_background_horizon(scr_visibility *visibility,uint8_t *planar,size_t capacity);
scr_status scr_background_mountains(scr_visibility *visibility,uint8_t *planar,size_t capacity);
#endif
