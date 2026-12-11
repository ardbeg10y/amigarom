#ifndef SCR_SAVE_H
#define SCR_SAVE_H
#include "scr_records.h"
/* Versioned native container, not a WHDLoad save disk. It stores only named
 * logical state ranges; no native pointers, rendering scratch or game assets.
 */
#define SCR_SAVE_BYTES 984u
scr_status scr_save_encode(const uint8_t *game,size_t size,const scr_records *records,
    int season_active,const uint8_t checkpoint[27],int checkpoint_valid,
    uint8_t *output,size_t capacity);
/* Validates length/version/CRC and logical bounds before changing any state. */
scr_status scr_save_decode(uint8_t *game,size_t size,scr_records *records,
    int *season_active,uint8_t checkpoint[27],int *checkpoint_valid,
    const uint8_t *input,size_t length);
#endif
