#include "scr_overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#v);exit(1);}}while(0)
static void put16(uint8_t*p,unsigned v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static unsigned get16(const uint8_t*p){return((unsigned)p[0]<<8)|p[1];}
static uint8_t *fixture(void){
    uint8_t *g=calloc(SCR_DATA_SIZE,1);unsigned i;
    CHECK(g);
    for(i=0;i<800;++i){g[0x11aa4+i*2u]=0xd9;g[0x11aa5+i*2u]=0;}
    put16(g+0x5beb6,0xffff);put16(g+0x5beb8,0x5555);
    put16(g+0x5beba,0x3333);put16(g+0x5bebc,0x0f0f);
    for(i=37;i<49;++i){
        uint8_t*p=g+0x5ba6c+i*16u;
        put16(p,i==37?0u:1u);put16(p+6,15);put16(p+8,2);put16(p+10,5);
    }
    put16(g+0x5b7b6,0x123);put16(g+0x5b7b8,0xabc);put16(g+0x5b7ba,0xdef);
    return g;
}
static void reference_pixel(uint8_t *g,unsigned x,unsigned y,unsigned color){
    unsigned plane;uint8_t mask=(uint8_t)(0x80u>>(x&7u));
    for(plane=0;plane<4;++plane){size_t p=plane*8000u+y*40u+x/8u;
        g[p]=(uint8_t)((g[p]&(uint8_t)~mask)|((color&(1u<<plane))?mask:0));}
}
static void synthetic(void){
    uint8_t *g=fixture(),*planar=calloc(32000,1),*reference=calloc(32000,1),*rgb=malloc(SCR_RGB_SIZE);
    scr_overlay *overlay=malloc(sizeof(*overlay));unsigned plane,pixel;uint8_t ids[2]={37,38};
    scr_contact_event command={SCR_CONTACT_EVENT_SPARK,0,15,1};
    CHECK(planar&&reference&&rgb&&overlay);
    CHECK(scr_overlay_init(overlay,g,SCR_DATA_SIZE)==SCR_OK);
    CHECK(overlay->used==400&&get16(overlay->cache)==0x8080);
    CHECK(get16(overlay->cache+2)==0x7f7f&&get16(overlay->cache+4)==0x5555);
    CHECK(scr_overlay_draw_masked(overlay,g,SCR_DATA_SIZE,planar,32000,0,1,2)==SCR_OK);
    for(plane=0;plane<4;++plane)
        CHECK(get16(planar+plane*8000u+82u)==get16(overlay->cache+2u+plane*2u));
    CHECK(scr_overlay_draw_masked(overlay,g,SCR_DATA_SIZE,planar,32000,37,1,2)==SCR_BAD_ARGUMENT);
    CHECK(scr_overlay_draw_masked(overlay,g,SCR_DATA_SIZE,planar,32000,0,20,2)==SCR_BAD_ARGUMENT);
    memset(planar,0,32000);
    CHECK(scr_overlay_draw_position(overlay,g,SCR_DATA_SIZE,planar,32000,0,31,16)==SCR_OK);
    for(pixel=0;pixel<16;++pixel){
        unsigned color=0;
        for(plane=0;plane<4;++plane)color|=((get16(g+0x5beb6+plane*2u)>>(15u-pixel))&1u)<<plane;
        if(color!=1u&&31u+pixel>=32u)reference_pixel(reference,31u+pixel,16,color);
    }
    CHECK(memcmp(planar,reference,32000)==0);
    CHECK(get16(g+0x5ba68)==0xffff&&get16(g+0x5ba6a)==1);
    memset(planar,0,32000);memset(reference,0,32000);
    CHECK(scr_overlay_draw_event(overlay,g,SCR_DATA_SIZE,planar,32000,&command)==SCR_OK);
    reference_pixel(reference,47,17,3);reference_pixel(reference,32,17,3);
    reference_pixel(reference,47,16,3);reference_pixel(reference,32,16,15);
    CHECK(memcmp(planar,reference,32000)==0);
    command.kind=SCR_CONTACT_EVENT_SAMPLE;
    CHECK(scr_overlay_draw_event(overlay,g,SCR_DATA_SIZE,planar,32000,&command)==SCR_BAD_ARGUMENT);
    memset(rgb,0x55,SCR_RGB_SIZE);
    CHECK(scr_overlay_draw_wheel_sprites_rgb(overlay,g,SCR_DATA_SIZE,rgb,SCR_RGB_SIZE,ids)==SCR_OK);
    CHECK(rgb[(5u*320u+32u)*3u]==0x11&&rgb[(5u*320u+32u)*3u+1u]==0x22);
    CHECK(rgb[(5u*320u+34u)*3u]==0xaa&&rgb[(5u*320u+34u)*3u+1u]==0xbb);
    CHECK(rgb[(20u*320u+34u)*3u]==0x55); /* VSTOP excludes source data row15 */
    g[0xd4db]=1;g[0xd560]=128;g[0xd4e3]=128;put16(g+0x5ba76,100);put16(g+0x5baa6,130);
    CHECK(scr_overlay_update_wheels(g,SCR_DATA_SIZE,ids)==SCR_OK);
    CHECK(g[0xd4db]==2&&g[0xd4e3]==0&&ids[0]==45&&ids[1]==40);
    g[0xd560]=255;g[0xd4e3]=1;put16(g+0xd630,0x8000);
    CHECK(scr_overlay_update_wheels(g,SCR_DATA_SIZE,ids)==SCR_OK&&g[0xd4db]==1);
    free(overlay);free(rgb);free(reference);free(planar);free(g);
}
static void actual(const char*path){
    uint8_t*g=malloc(SCR_DATA_SIZE),*planar=calloc(32000,1);
    scr_overlay*overlay=malloc(sizeof(*overlay));FILE*f=fopen(path,"rb");unsigned i;
    CHECK(g&&planar&&overlay&&f);CHECK(fread(g,1,SCR_DATA_SIZE,f)==SCR_DATA_SIZE);CHECK(fclose(f)==0);
    CHECK(scr_overlay_init(overlay,g,SCR_DATA_SIZE)==SCR_OK);
    CHECK(overlay->used<=SCR_OVERLAY_CACHE_BYTES);
    for(i=0;i<3;++i){g[0xd4db]=(uint8_t)i;g[0xd462]=1;g[0xd469]=(uint8_t)i;
        CHECK(scr_overlay_draw_gameplay_cockpit(overlay,g,SCR_DATA_SIZE,planar,32000)==SCR_OK);
        CHECK(g[0xd469]==(i+1u)%3u);}
    printf("Decoded40bitmapobjects +12sprites, bitmap cache %u bytes\n",(unsigned)overlay->used);
    free(overlay);free(planar);free(g);
}
int main(int argc,char**argv){synthetic();if(argc==2)actual(argv[1]);puts("Overlay masks, clipping, events, palette, sprite and wheel checks passed");return 0;}
