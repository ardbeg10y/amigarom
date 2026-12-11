#ifndef SCR_DAMAGE_H
#define SCR_DAMAGE_H
#include "scr_physics.h"
#include "scr_overlay.h"
typedef struct {
    uint32_t iterations,random_calls,pixel_writes;
    uint16_t plot_pixel_offset;
    uint8_t plot_offset_written,wreck_requested;
} scr_damage_report;
typedef enum {SCR_DAMAGE_EXISTING_HOLE,SCR_DAMAGE_NEW_HOLE,SCR_DAMAGE_UNDAMAGED} scr_damage_hole_kind;
/* Exact pixel-dependent updateDamageBarHUD, using the shared original RNG.
 * Reads only first; draws to both source buffers. Mirror may be NULL or alias
 * first when a host deliberately stores only the selected frame. Capacity is
 * the byte capacity of each supplied buffer, at least32000.
 */
scr_status scr_damage_update(scr_physics *physics,uint8_t *first,uint8_t *mirror,
                               size_t capacity,scr_damage_report *report);
scr_status scr_damage_hole(const scr_overlay *overlay,uint8_t *game,size_t size,
                             uint8_t *first,uint8_t *mirror,size_t capacity,
                             scr_damage_hole_kind kind,unsigned slot);
scr_status scr_damage_all_holes(const scr_overlay *overlay,uint8_t *game,size_t size,
                                  uint8_t *first,uint8_t *mirror,size_t capacity);
#endif
