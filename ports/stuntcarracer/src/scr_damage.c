/* Original StuntCarRacer.s tag1.1 pixel/RNG damage feedback and hole sprites.
 * Plot jump-table control is represented explicitly, not by executable writes.
 */
#include "scr_damage.h"
#include <string.h>
enum {
    FORCE=0xd44f,DAMAGE=0xd455,BLINK=0xd46c,TARGET=0xd4b6,MESSAGE_ACTIVE=0xd48e,
    WHEEL_BASE=0xd4dd,GAME_MODE=0xd4e2,WRECK=0xd5a2,HOLE=0xe2cf,
    NETWORK=0x4953c,MESSAGE_MODE=0x4ff5a,MESSAGE_INDEX=0x4ff5b,
    VERTICAL=0x57baa,COLOR=0x57bab,PARAMETERS=0x5ba6c
};
static uint16_t r16(const uint8_t *g,size_t p){return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static int signed8(uint8_t a){return a<128u?(int)a:(int)a-256;}
static int pixel(const uint8_t *frame,unsigned x,unsigned y) {
    unsigned plane;uint8_t bit=(uint8_t)(0x80u>>(x&7u));
    for(plane=0;plane<4u;++plane)if(frame[plane*SCR_PLANE_SIZE+y*40u+x/8u]&bit)return 1;
    return 0;
}
static void plot(uint8_t *first,uint8_t *mirror,unsigned x,unsigned y,uint8_t color,scr_damage_report *report) {
    unsigned plane;uint8_t bit=(uint8_t)(0x80u>>(x&7u));
    for(plane=0;plane<4u;++plane){
        size_t p=plane*SCR_PLANE_SIZE+y*40u+x/8u;
        first[p]=(uint8_t)((first[p]&(uint8_t)~bit)|((color&(1u<<plane))?bit:0));
        if(mirror)mirror[p]=(uint8_t)((mirror[p]&(uint8_t)~bit)|((color&(1u<<plane))?bit:0));
    }
    report->pixel_writes+=mirror?2u:1u;
    report->plot_pixel_offset=(uint16_t)((unsigned)color*32u+2u);report->plot_offset_written=1;
}
static void wreck(uint8_t *g,scr_damage_report *report) {
    if(g[BLINK])return;
    if(g[GAME_MODE]!=0x40u && g[GAME_MODE]!=0x80u)g[GAME_MODE]=g[NETWORK];
    g[WRECK]=2;g[WHEEL_BASE]=0x92;g[BLINK]=0x3c;
    g[MESSAGE_ACTIVE]=0x80;g[MESSAGE_MODE]=2;g[MESSAGE_INDEX]=0;report->wreck_requested=1;
}
scr_status scr_damage_update(scr_physics *p,uint8_t *first,uint8_t *mirror,size_t capacity,scr_damage_report *report) {
    uint8_t *g;
    if(!p || !p->data || !first || !report)return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    memset(report,0,sizeof(*report));g=p->data;
    while(g[TARGET]>g[DAMAGE]){
        uint8_t old_vertical=g[VERTICAL],vertical=old_vertical;unsigned x,y;
        if(report->iterations++>=512u)return SCR_BAD_ARGUMENT;
        ++g[DAMAGE];
        if(!(g[DAMAGE]&1u)){
            uint16_t random_word;uint8_t random;
            scr_status status=scr_physics_random(p,&random_word);
            if(status!=SCR_OK)return status;
            ++report->random_calls;random=(uint8_t)random_word;
            if(random&1u){
                if(random&2u){
                    if(vertical<5u || (random&4u)){
                        if(vertical>=5u)--vertical;
                        ++vertical;
                    }else --vertical;
                }else{
                    if(vertical<3u){if(!(random&4u))++vertical;}
                    else --vertical;
                }
            }
        }
        g[COLOR]=signed8(vertical)>signed8(old_vertical)?0x0c:0x0b;g[VERTICAL]=vertical;
        if(g[DAMAGE]>=0xf0u){--g[DAMAGE];wreck(g,report);return SCR_OK;}
        x=40u+g[DAMAGE];y=vertical&7u;
        if(x>=SCR_WIDTH || y<2u)return SCR_BAD_ARGUMENT;
        if(pixel(first,x,y)){
            plot(first,mirror,x,y,0,report);plot(first,mirror,x,y-1u,0,report);
            plot(first,mirror,x,y-2u,g[COLOR],report);
        }else{
            unsigned i;
            ++g[TARGET];
            if(!g[TARGET]){wreck(g,report);return SCR_OK;}
            for(i=0;i<3u;++i)g[FORCE+i]=g[TARGET];
        }
    }
    return SCR_OK;
}
scr_status scr_damage_hole(const scr_overlay *overlay,uint8_t *g,size_t size,uint8_t *first,uint8_t *mirror,
                            size_t capacity,scr_damage_hole_kind kind,unsigned slot) {
    unsigned object,value;size_t parameter;scr_status status;
    if(!overlay || !g || !first || slot>=10u || (unsigned)kind>SCR_DAMAGE_UNDAMAGED)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    value=(uint8_t)((uint8_t)(slot*2u)+slot+6u);
    object=23u+(unsigned)kind*2u+(value&1u);value>>=1;
    parameter=PARAMETERS+object*16u;w16(g,parameter+8u,(uint16_t)value);
    status=scr_overlay_draw_masked(overlay,g,size,first,capacity,object,(uint16_t)value,r16(g,parameter+10u));
    if(status!=SCR_OK)return status;
    if(mirror && mirror!=first)status=scr_overlay_draw_masked(overlay,g,size,mirror,capacity,object,(uint16_t)value,r16(g,parameter+10u));
    return status;
}
scr_status scr_damage_all_holes(const scr_overlay *overlay,uint8_t *g,size_t size,uint8_t *first,uint8_t *mirror,size_t capacity) {
    int slot;
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    for(slot=9;slot>=0;--slot){
        scr_status status=scr_damage_hole(overlay,g,size,first,mirror,capacity,
            signed8((uint8_t)slot)>=signed8(g[HOLE])?SCR_DAMAGE_EXISTING_HOLE:SCR_DAMAGE_UNDAMAGED,(unsigned)slot);
        if(status!=SCR_OK)return status;
    }
    return SCR_OK;
}
