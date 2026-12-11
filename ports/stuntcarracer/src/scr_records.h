#ifndef SCR_RECORDS_H
#define SCR_RECORDS_H
#include "scr_data.h"
/* The original two BSS tables, 16 rows (normal/super) of 16 bytes each.
 * Each row stores 12 name bytes, three BCD time bytes, and one spare byte.
 */
typedef struct {uint8_t lap[256],race[256];} scr_records;
scr_status scr_records_init(scr_records *records,const uint8_t *game,size_t size);
/* Original transferLapRecords, including track remapping and super-league
 * bank. load!=0 imports the selected row into original menu/time fields;
 * load==0 exports those fields. File IO is a separate native boundary.
 */
scr_status scr_records_transfer(scr_records *records,uint8_t *game,size_t size,int load);
#endif
