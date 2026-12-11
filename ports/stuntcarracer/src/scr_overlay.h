#ifndef SCR_OVERLAY_H
#define SCR_OVERLAY_H
#include "scr_contact.h"

#define SCR_OVERLAY_OBJECTS 52u
#define SCR_OVERLAY_CACHE_BYTES 31400u
#define SCR_OVERLAY_SPRITE_BYTES 864u
typedef struct {uint32_t offset,bytes;uint8_t bitmap;} scr_overlay_object;
typedef struct {
    uint8_t cache[SCR_OVERLAY_CACHE_BYTES];
    scr_overlay_object object[SCR_OVERLAY_OBJECTS];
    uint8_t sprites[SCR_OVERLAY_SPRITE_BYTES]; /* 12 original 72-byte blocks */
    uint32_t used,ready;
} scr_overlay;

/* Original loadBitmapData conversion, using original sprite-sheet words and
 * decoded cockpit data for objects10..14. Hardware sprite IDs37..48 are not
 * four-plane bitmaps and are explicitly rejected by the four-plane APIs.
 * Keep this ~32KB context on the heap on small-stack target tasks.
 */
scr_status scr_overlay_init(scr_overlay *overlay,const uint8_t *game,size_t size);
/* The source masked routine uses destination x in 16-pixel WORD units. */
scr_status scr_overlay_draw_masked(const scr_overlay *overlay,uint8_t *game,size_t size,
                                    uint8_t *planar,size_t capacity,unsigned object,
                                    uint16_t x_word,uint16_t y);
/* Source renderGraphicsObjectAtPosition uses signed WORD pixel positions and
 * clips to the source 256x128 viewport at (32,16). Original scratch writes
 * and shifted two-word masks are retained.
 */
scr_status scr_overlay_draw_position(const scr_overlay *overlay,uint8_t *game,size_t size,
                                      uint8_t *planar,size_t capacity,unsigned object,
                                      uint16_t x,uint16_t y);
/* SAMPLE commands belong to audio and return SCR_BAD_ARGUMENT here. */
scr_status scr_overlay_draw_event(const scr_overlay *overlay,uint8_t *game,size_t size,
                                   uint8_t *planar,size_t capacity,const scr_contact_event *event);
/* Source top bars/wheel bitmap/engine/exhaust/flame order. Caller has already
 * run the source suspension graphics update. Updates flameAnimationFrame.
 * Hardware wheel sprites and fast/chip composition are separate, not implied.
 */
scr_status scr_overlay_draw_gameplay_cockpit(const scr_overlay *overlay,uint8_t *game,size_t size,
                                              uint8_t *planar,size_t capacity);
/* Source updateWheelGraphics state, returning hardware sprite0/1 object IDs.
 * The caller applies the source displayUpdateFlag/disableWheelUpdateFlag gate.
 */
scr_status scr_overlay_update_wheels(uint8_t *game,size_t size,uint8_t indices[2]);
/* Explicit software RGB interpretation of the original 2-plane sprite blocks.
 * Source sprite palette has 4-bit channels and color0 is transparent. This is
 * not copper/DMA/beam emulation; bitmap functions never misread these as BOBs.
 */
scr_status scr_overlay_draw_wheel_sprites_rgb(const scr_overlay *overlay,const uint8_t *game,size_t size,
                                               uint8_t *rgb,size_t capacity,const uint8_t indices[2]);
#endif
