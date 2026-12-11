#include "scr_farview.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v){w16(g,p,(uint16_t)(v>>16));w16(g,p+2,(uint16_t)v);}
static unsigned r16(const uint8_t *g,size_t p){return((unsigned)g[p]<<8)|g[p+1];}
int main(void){
    uint8_t *game=calloc(SCR_DATA_SIZE,1);scr_visibility *v=calloc(1,sizeof(*v));
    static const uint16_t record[7]={0,200,400,0,240,400,0};unsigned i;
    assert(game&&v);assert(scr_visibility_init(v,game,SCR_DATA_SIZE)==SCR_OK);
    game[0xe31a]=2;game[0x57730]=1;game[0x57731]=40;game[0x57732]=255;
    assert(scr_farview_initialize_depth(v)==SCR_OK);
    assert(game[0x57770]==120&&game[0x57771]==40);
    game[0xe333]=8;assert(scr_farview_initialize_depth(v)==SCR_BAD_TRACK);game[0xe333]=0;
    game[0xe31a]=81;assert(scr_farview_initialize_depth(v)==SCR_BAD_TRACK);game[0xe31a]=1;
    for(i=0;i<7u;++i)w16(v->segment_geometry,i*2u,record[i]);
    v->segment_data[0]=0;w32(game,0x57a02,SCR_FARVIEW_GEOMETRY_BASE+14u);
    game[0x57770]=8;w16(game,0xdb52,0x7fff);
    assert(scr_farview_transform(v)==SCR_OK);
    assert(game[0x579fa]==8&&r16(game,0xd8b4)==128&&r16(game,0xd8b6)==128);
    assert(r16(game,0xd9f4)==64&&r16(game,0xd9f6)==64);
    assert(r16(game,0xd7ec)==0x8000&&r16(game,0xd7ee)==0x8000);
    game[0x57770]=12;game[0xd485]=0;
    assert(scr_farview_transform(v)==SCR_OK&&game[0x579fa]==12); /* Original ring wrap. */
    w16(v->segment_geometry,0,0x8000);game[0x57770]=8;
    assert(scr_farview_transform(v)==SCR_OK&&r16(game,0xd7ec)==0x200);
    assert(scr_farview_project_x(v,3,0,1)==SCR_BAD_ARGUMENT);
    assert(scr_farview_project_y(v,4,0x8000,1)==SCR_BAD_ARGUMENT);
    assert(scr_farview_generate(v,NULL)==SCR_BAD_ARGUMENT);
    v->segment_data[0]=13;assert(scr_farview_transform(v)==SCR_BAD_TRACK);v->segment_data[0]=0;
    w32(game,0x57a02,0);assert(scr_farview_transform(v)==SCR_BAD_TRACK);
    assert(scr_farview_transform(NULL)==SCR_BAD_ARGUMENT);
    v->size=0;assert(scr_farview_transform(v)==SCR_BAD_SIZE);
    free(v);free(game);puts("far view tests passed");return 0;
}
