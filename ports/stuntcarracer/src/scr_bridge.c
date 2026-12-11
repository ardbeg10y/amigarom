#include "scr_bridge.h"

static uint16_t r16(const uint8_t *g,size_t p) {
    return (uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);
}
static void w16(uint8_t *g,size_t p,uint16_t v) {
    g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;
}
scr_status scr_bridge_update(scr_track_context *track,unsigned frame_multiplier,uint8_t *vertices,
                             size_t capacity,int *changed) {
    uint8_t *g;
    uint16_t raw,phase,increment,distance=0,height;
    size_t curve;
    unsigned index=2,count=15,i;
    static const unsigned first[]={6,12,76,82},second[]={20,26,62,68};
    if(changed)*changed=0;
    if(!track || !track->data || (frame_multiplier!=6u && frame_multiplier!=7u))return SCR_BAD_ARGUMENT;
    if(track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=track->data;
    if(g[0xe333]!=5u)return SCR_OK;
    if((g[0xd41c]>=0x33u && g[0xd41c]<0x38u) ||
       (g[0xd41d]>=0x33u && g[0xd41d]<0x38u) ||
       (g[0xd41d]<0x38u && g[0xd41d]>=0x30u && g[0xd43f])) {
        g[0xd43f]=0x0c;return SCR_OK;
    }
    if(vertices && capacity<84u)return SCR_BAD_SIZE;
    if(track->geometry_base>track->size || track->size-track->geometry_base<65536u)return SCR_BAD_TRACK;
    raw=r16(g,0x108a2u+0xbeu);
    curve=(size_t)track->geometry_base+(uint16_t)(((unsigned)raw<<8 | raw>>8)-0xb100u);
    if(curve>track->size || track->size-curve<0x48u)return SCR_BAD_TRACK;
    g[0xd4b0]=(uint8_t)((unsigned)g[0xd4b0]+g[0xd4a9]);
    if(g[0xd4b0]>=0xc0u)g[0xd4b0]=0;
    w16(g,0xd52a,0);g[0xd43f]=0;
    phase=(uint16_t)((unsigned)g[0xd4b0]-16u*frame_multiplier);
    if(phase&0x8000u)phase=(uint16_t)~phase;
    increment=(uint16_t)((unsigned)phase*5u+128u);w16(g,0xd4f6,increment);
    w16(g,0xd5c0,raw);
    do {
        distance=(uint16_t)((unsigned)distance+increment);w16(g,0xd52a,distance);
        do {
            uint8_t high=(uint8_t)(distance>>8);
            unsigned mirror;
            if(index==0x20u)high|=0x80u;
            g[curve+index++]=high;g[curve+index++]=(uint8_t)distance;
            g[0xd41b]=(uint8_t)index;mirror=0x48u-index;
            g[curve+mirror]=high;g[curve+mirror+1u]=(uint8_t)distance;
        }while(index==0x12u);
    }while(--count);
    if(g[0xd471] && vertices) {
        /* The first source high/low pair intentionally uses offsets10/13. */
        height=(uint16_t)((((unsigned)g[curve+0x10u]<<8)|g[curve+0x13u])&0x7fffu);
        height=(uint16_t)((unsigned)height+r16(g,0xdfb6));
        for(i=0;i<4u;++i)w16(vertices,first[i],height);
        height=(uint16_t)(r16(g,curve+0x20u)&0x7fffu);
        height=(uint16_t)((unsigned)height+r16(g,0xdfb8));
        for(i=0;i<4u;++i)w16(vertices,second[i],height);
    }
    g[0xd471]=0x80;
    if(changed)*changed=1;
    return SCR_OK;
}
