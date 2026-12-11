#ifndef SCR_HUD_H
#define SCR_HUD_H
#include "scr_data.h"
/* Primary original gameplay font; alternate player-name font is unsupported. */
scr_status scr_hud_character(uint8_t *game,size_t size,uint8_t *planar,
                              size_t capacity,uint8_t character);
scr_status scr_hud_lap_time(uint8_t *game,size_t size,uint8_t *planar,
                            size_t capacity,uint8_t visible,unsigned row,unsigned slot);
scr_status scr_hud_fuel(uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
scr_status scr_hud_labels(uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
/* Complete speedometer state and two-row bar; one native framebuffer replaces
 * source writes to both display buffers. */
scr_status scr_hud_speedometer(uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
scr_status scr_hud_message(uint8_t *game,size_t size,uint8_t *planar,size_t capacity);
scr_status scr_hud_distance(uint8_t *game,size_t size,uint8_t *planar,size_t capacity,
                            unsigned *leader_object);
void scr_hud_colors(uint8_t *game,unsigned background,unsigned foreground);
#endif
