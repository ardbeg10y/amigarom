#ifndef SCR_WHDLOAD_H
#define SCR_WHDLOAD_H

#include "scr_save.h"
#include "scr_league.h"

#define SCR_WHDLOAD_SLOTS 30u
#define SCR_WHDLOAD_SAVE_BYTES (53u * 512u)
#define SCR_WHDLOAD_TIMES_BYTES 512u

/* Slot numbers are one-based. A legacy campaign stores division, ranking,
 * damage and encoded driver name. It has no in-progress race or round. */
scr_status scr_whdload_read_career(const uint8_t *archive, size_t length,
    unsigned slot, uint8_t career[SCR_LEAGUE_STATE_BYTES]);
/* Creates a new full-sized archive with only the specified slot populated. */
scr_status scr_whdload_write_career(uint8_t *archive, size_t length,
    unsigned slot, const uint8_t career[SCR_LEAGUE_STATE_BYTES]);
scr_status scr_whdload_read_times(scr_records *records, const uint8_t *data,
    size_t length);

#endif
