#include "scr_trackdraw.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v; }
static void put32(uint8_t *p,uint32_t v) { put16(p,(uint16_t)(v>>16));put16(p+2,(uint16_t)v); }
static unsigned pixel(const uint8_t *p,unsigned x,unsigned y) {
    size_t i=(size_t)y*40u+x/8u;unsigned plane,v=0,mask=128u>>(x%8u);
    for(plane=0;plane<4u;++plane)if(p[i+plane*8000u]&mask)v|=1u<<plane;
    return v;
}
static uint32_t add(scr_trackdraw *d,int x0,int y0,int x1,int y1,uint8_t *flags) {
    scr_scene_source_edge e;size_t offset=d->edge_used,i;
    assert(scr_scene_build_source_edge(x0,y0,x1,y1,0,&e)==SCR_OK);
    assert(offset+10u+e.count*2u<=d->edges_size);
    put16(d->edges+offset,e.top_y);put16(d->edges+offset+2,e.bottom_y);
    put16(d->edges+offset+4,e.start_x);put16(d->edges+offset+6,e.end_x);
    for(i=0;i<e.count;++i)put16(d->edges+offset+8u+i*2u,e.samples[i]);
    put16(d->edges+offset+8u+e.count*2u,0x8000u);
    d->edge_used+=10u+e.count*2u;if(flags)*flags=e.flags;
    return d->edge_base+(uint32_t)offset;
}
int main(void) {
    uint8_t edges[10272]={0},planar[SCR_PLANAR_SIZE]={0},queue_data[96]={0};
    uint8_t *game=(uint8_t *)calloc(SCR_DATA_SIZE,1);uint32_t handles[4],invalid[4];
    scr_trackdraw d={0};scr_scene_source_queue q={0};unsigned x,y;size_t i;
    assert(game);d.edges=edges;d.edges_size=sizeof(edges);d.edge_base=0x1000;
    d.planar=planar;d.planar_size=sizeof(planar);d.game=game;d.game_size=SCR_DATA_SIZE;
    handles[0]=add(&d,80,100,20,100,NULL);handles[1]=add(&d,20,100,20,30,NULL);
    handles[2]=add(&d,20,30,80,30,NULL);handles[3]=add(&d,80,30,80,100,NULL);
    assert(scr_trackdraw_quad(&d,handles,11)==SCR_OK);
    assert(d.pixels==4200u);
    for(y=0;y<200u;++y)for(x=0;x<320u;++x)
        assert(pixel(planar,x,y)==((x>=52u && x<112u && y>=46u && y<116u)?11u:0u));
    assert(scr_trackdraw_quad(&d,handles,2)==SCR_OK);assert(pixel(planar,60,50)==2u);
    memcpy(invalid,handles,sizeof(handles));invalid[1]=0x0fffu;
    assert(scr_trackdraw_quad(&d,invalid,2)==SCR_BAD_ARGUMENT);
    assert(scr_trackdraw_quad(&d,handles,16)==SCR_BAD_ARGUMENT);
    assert(scr_trackdraw_quad(&d,NULL,1)==SCR_BAD_ARGUMENT);
    d.planar_size=SCR_PLANAR_SIZE-1u;assert(scr_trackdraw_quad(&d,handles,1)==SCR_BAD_SIZE);d.planar_size=sizeof(planar);
    d.edges_size=8;assert(scr_trackdraw_edge(&d,handles[0],1)==SCR_TRUNCATED);d.edges_size=sizeof(edges);
    edges[8]=2;edges[9]=0;assert(scr_trackdraw_quad(&d,handles,1)==SCR_BAD_ARGUMENT);
    edges[8]=0x80;edges[9]=0;
    memset(planar,0,sizeof(planar));d.edge_used=0;d.pixels=0;
    handles[0]=add(&d,0,100,1,98,NULL);
    assert(scr_trackdraw_edge(&d,handles[0],15)==SCR_OK);
    assert(d.pixels==2u);assert(pixel(planar,32,113)==15u);assert(pixel(planar,33,113)==15u);
    assert(pixel(planar,34,113)==0u);assert(pixel(planar,32,114)==0u);
    /* Fully horizontal/clipped chains consume at most two switches on each
     * side; the original shared budget stays zero after the third empty read. */
    d.edge_used=0;
    for(i=0;i<4u;++i)handles[i]=add(&d,20,100,30,100,NULL);
    assert(scr_trackdraw_quad(&d,handles,1)==SCR_OK);assert(game[0x581a0]==0u);
    assert(game[0xd558]==0u && game[0xd559]==100u);
    memset(planar,0,sizeof(planar));d.edge_used=0;d.pixels=0;
    handles[0]=add(&d,80,100,20,100,NULL);handles[1]=add(&d,20,100,50,30,NULL);
    handles[2]=add(&d,50,30,80,100,NULL);
    assert(scr_trackdraw_triangle(&d,handles,3)==SCR_OK);assert(d.pixels>1500u && d.pixels<2500u);
    assert(pixel(planar,82,80)==3u);assert(pixel(planar,50,80)==0u);
    assert(scr_trackdraw_polygon(&d,handles,3,3,0,3)==SCR_BAD_ARGUMENT);
    q.records=queue_data;q.records_size=sizeof(queue_data);q.queue_offset=64;q.current_offset=32;
    assert(scr_trackdraw_queue(&q,SCR_SCENE_OPPONENT,&d)==SCR_BAD_ARGUMENT);
    q.records_size=93;assert(scr_trackdraw_queue(&q,SCR_SCENE_TRACK_SURFACE,&d)==SCR_TRUNCATED);
    q.records_size=sizeof(queue_data);q.queue_offset=63;
    assert(scr_trackdraw_queue(&q,SCR_SCENE_TRACK_SURFACE,&d)==SCR_BAD_ARGUMENT);
    q.queue_offset=64;put32(queue_data+64+24,0);game[0xd461]=0xff;game[0xd4d2]=0xff;
    assert(scr_trackdraw_queue(&q,SCR_SCENE_TRACK_SURFACE,&d)==SCR_OK);
    assert(q.barrier_offset==64u && game[0xd461]==0u && game[0xd4d2]==0u);
    free(game);puts("trackdraw: source fills, edge boundary caps, scratch transitions and bounds passed");return 0;
}
