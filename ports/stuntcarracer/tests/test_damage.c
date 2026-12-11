#include "scr_damage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned color_at(const uint8_t *f,unsigned x,unsigned y) {
    unsigned p,result=0;
    for(p=0;p<4u;++p)if(f[p*SCR_PLANE_SIZE+y*40u+x/8u]&(0x80u>>(x&7u)))result|=1u<<p;
    return result;
}
int main(void) {
    uint8_t *g=calloc(SCR_DATA_SIZE,1),*first=malloc(SCR_PLANAR_SIZE),*mirror=malloc(SCR_PLANAR_SIZE);
    scr_physics physics;scr_damage_report report;scr_overlay overlay;
    assert(g && first && mirror);
    assert(scr_physics_init(&physics,g,SCR_DATA_SIZE,0)==SCR_OK);
    memset(first,255,SCR_PLANAR_SIZE);memset(mirror,255,SCR_PLANAR_SIZE);
    g[0xd4b6]=1;g[0x57baa]=4;
    assert(scr_damage_update(&physics,first,mirror,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(g[0xd455]==1 && g[0xd4b6]==1 && g[0x57baa]==4 && g[0x57bab]==11);
    assert(report.iterations==1 && report.random_calls==0 && report.pixel_writes==6);
    assert(report.plot_offset_written && report.plot_pixel_offset==354 && !report.wreck_requested);
    assert(color_at(first,41,4)==0 && color_at(first,41,3)==0 && color_at(first,41,2)==11);
    assert(color_at(first,40,4)==15 && !memcmp(first,mirror,SCR_PLANAR_SIZE));
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(!report.iterations && !report.plot_offset_written);
    g[0xd4b6]=2;
    assert(scr_damage_update(&physics,first,first,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(report.random_calls==1 && g[0xd455]==2);

    memset(g,0,SCR_DATA_SIZE);memset(first,0,SCR_PLANAR_SIZE);g[0xd4b6]=1;g[0x57baa]=4;g[0x4953c]=7;
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(g[0xd455]==239 && g[0xd4b6]==240);
    assert(report.iterations==240 && report.random_calls==120 && !report.pixel_writes && report.wreck_requested);
    assert(g[0xd44f]==240 && g[0xd450]==240 && g[0xd451]==240);
    assert(g[0xd46c]==0x3c && g[0xd5a2]==2 && g[0xd4dd]==0x92 && g[0xd4e2]==7);
    assert(g[0xd48e]==0x80 && g[0x4ff5a]==2 && !g[0x4ff5b]);
    g[0xd46c]=1;g[0xd5a2]=0;g[0xd4b6]=240;
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(!report.wreck_requested && !g[0xd5a2] && g[0xd46c]==1);

    memset(g,0,SCR_DATA_SIZE);g[0xd4b6]=255;g[0x57baa]=4;g[0xd4e2]=0x40;g[0x4953c]=7;
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_OK);
    assert(g[0xd455]==1 && !g[0xd4b6] && !g[0xd44f] && g[0xd4e2]==0x40);
    assert(report.iterations==1 && !report.random_calls && report.wreck_requested);

    assert(scr_damage_update(NULL,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_BAD_ARGUMENT);
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE-1,&report)==SCR_BAD_SIZE);
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,NULL)==SCR_BAD_ARGUMENT);
    memset(&overlay,0,sizeof(overlay));
    assert(scr_damage_hole(&overlay,g,SCR_DATA_SIZE,first,NULL,SCR_PLANAR_SIZE,SCR_DAMAGE_NEW_HOLE,10)==SCR_BAD_ARGUMENT);
    assert(scr_damage_hole(&overlay,g,SCR_DATA_SIZE,first,NULL,SCR_PLANAR_SIZE,(scr_damage_hole_kind)-1,0)==SCR_BAD_ARGUMENT);
    g[0xd455]=0;g[0xd4b6]=1;g[0x57baa]=0;
    assert(scr_damage_update(&physics,first,NULL,SCR_PLANAR_SIZE,&report)==SCR_BAD_ARGUMENT);
    free(mirror);free(first);free(g);puts("damage tests passed");return 0;
}
