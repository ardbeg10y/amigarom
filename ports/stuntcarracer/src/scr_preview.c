#include "scr_preview.h"
#include "scr_segmentview.h"
#include "scr_farview.h"
#include "scr_trackdraw.h"
#include "scr_hud.h"
#include "scr_physics.h"
#include "scr_bridge.h"
#include "scr_mountains.h"
#include <stdlib.h>
#include <string.h>

struct scr_preview {
    uint8_t *game,*background,*planar,*rgb;
    scr_visibility visibility;
    scr_track_context track;
};
static uint16_t r16(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void w16(uint8_t *g,size_t p,uint16_t n){g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n;}
static void w32(uint8_t *g,size_t p,uint32_t n){w16(g,p,(uint16_t)(n>>16));w16(g,p+2u,(uint16_t)n);}
static int32_t s16(uint16_t n){return n<0x8000u?(int32_t)n:(int32_t)n-65536;}
#define TRY(expression) do{scr_status s_=(expression);if(s_!=SCR_OK)return s_;}while(0)
typedef struct {scr_visibility *visibility;scr_trackdraw draw;} composition;
static void queue_to_game(scr_visibility *v,const scr_scene_source_queue *q){
    uint8_t *g=v->data;w16(g,0x59a48,q->queue_offset);w16(g,0xd51e,q->minimum_offset);
    w16(g,0x5b3e6,q->current_offset);w16(g,0x5b3e8,q->barrier_offset);w16(g,0xd512,q->opponent_offset);
}
static scr_status draw(scr_scene_source_queue *queue,scr_scene_draw_operation op,void *user){
    composition *c=user;scr_visibility *v=c->visibility;scr_status status;
    queue_to_game(v,queue);c->draw.edge_used=v->edge_used;
    status=scr_trackdraw_queue(queue,op,&c->draw);
    v->edge_used=c->draw.edge_used;w32(v->data,0x59a44,SCR_VIS_EDGE_BASE+(uint32_t)v->edge_used);
    queue_to_game(v,queue);return status;
}
static scr_status segment(scr_visibility *v,scr_track_context *t,uint8_t x,uint8_t z,uint8_t *planar){
    uint8_t *g=v->data,coordinate=0,index=0,a=x,b=z;int outside;composition c;scr_scene_source_queue queue;
    g[0xd48b]=x;g[0xd48d]=z;
    if(g[0xd530]&0x80u){
        if(g[0xd530]&0x40u){a=(uint8_t)(0u-z);b=x;}
        else{a=(uint8_t)(0u-x);b=(uint8_t)(0u-z);}
    }else if(g[0xd530]&0x40u){a=z;b=(uint8_t)(0u-x);}
    g[0xd4d5]=a;g[0xd4d6]=b;w16(g,0xd526,0);g[0xd458]=0;
    TRY(scr_track_lookup_grid(t,&coordinate,&index,&outside));
    if(outside || index==0xffu)return SCR_OK;
    if(index>=g[0xe31a])return SCR_BAD_TRACK;
    g[0xd485]=index;g[0xd4c5]=0;g[0xd514]=0x80;g[0xd516]=0x80;
    TRY(scr_segmentview_transform(v,t));
    g[0xd49a]=0xe0;g[0xd55a]=0x80;
    if(s16(r16(g,0xd9f0))>s16(r16(g,0xd9f2)) ||
       s16(r16(g,0xda00))>s16(r16(g,0xda02)) ||
       s16(r16(g,0xd9f0u+g[0xd45a]))>s16(r16(g,0xd9f2u+g[0xd45a])))g[0xd55a]=0;
    g[0xd466]=0;
    if(!(g[0xd44d]&0xc0u) && !(g[0xd4f2]&0x40u))g[0xd466]=0x80;
    g[0xd6d0]=0;g[0xd6d0u+g[0xd45a]]=0;
    w16(g,0x59a48,(uint16_t)(r16(g,0xd51e)+0x10u));
    g[0x5b3da]=0;g[0xd514]=0;g[0xd4e4]=0;v->edge_used=0;w32(g,0x59a44,SCR_VIS_EDGE_BASE);
    TRY(scr_visibility_preview_edges(v));
    memset(&c,0,sizeof(c));c.visibility=v;c.draw.edges=v->edges;c.draw.edges_size=sizeof(v->edges);
    c.draw.edge_used=v->edge_used;c.draw.edge_base=SCR_VIS_EDGE_BASE;c.draw.planar=planar;
    c.draw.planar_size=SCR_PLANAR_SIZE;c.draw.game=g;c.draw.game_size=v->size;
    TRY(scr_visibility_queue_state(v,&queue));TRY(scr_scene_source_near(&queue,draw,&c));queue_to_game(v,&queue);
    return SCR_OK;
}
scr_status scr_preview_frame(scr_visibility *v,scr_track_context *t,const uint8_t *background,
    size_t background_size,uint8_t *planar,size_t capacity){
    uint8_t *g,angle;unsigned plane;int z,x;
    if(!v || !t || !v->data || t->data!=v->data || !background || !planar)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE || t->size<SCR_DATA_SIZE || background_size<SCR_PLANAR_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    g=v->data;angle=g[0xd457]&3u;
    w16(g,0xd51e,0x60);g[0xd468]=0x80;
    g[0xd5d8]=g[0x51e52u+angle];g[0xd5e0]=g[0x51e56u+angle];g[0xd5e6]=g[0x51e5au+angle];
    g[0xd5dc]=3;g[0xd5dd]=0xf0;g[0xd5c8]=0;w16(g,0xd542,0x700);
    TRY(scr_visibility_prepare(v));
    for(plane=0;plane<4u;++plane)memcpy(planar+plane*SCR_PLANE_SIZE+0x140u,background+plane*SCR_PLANE_SIZE+0x140u,0x1540);
    g[0xd48f]=0x80;
    for(z=16;z>=0;--z){
        g[0xd493]=0;
        for(x=8;x>0;--x)TRY(segment(v,t,(uint8_t)x,(uint8_t)z,planar));
        g[0xd493]=0x80;
        for(x=-8;x<=0;++x)TRY(segment(v,t,(uint8_t)x,(uint8_t)z,planar));
    }
    g[0xd48f]=0;w16(g,0xd51e,0);g[0xd468]=0;return SCR_OK;
}
static scr_status text(scr_preview *p,uint8_t index){
    uint8_t *g=p->game;unsigned length=0;
    do{uint8_t c=g[0x55c54u+index];if(c==0xffu)return SCR_OK;
        TRY(scr_hud_character(g,SCR_DATA_SIZE,p->background,SCR_PLANAR_SIZE,c));++index;
    }while(++length<256u);
    return SCR_BAD_ARGUMENT;
}
static scr_status redraw(scr_preview *p){
    TRY(scr_preview_frame(&p->visibility,&p->track,p->background,SCR_PLANAR_SIZE,p->planar,SCR_PLANAR_SIZE));
    return scr_planar_rgb(p->planar,SCR_PLANAR_SIZE,p->game+0x1d274,32,p->rgb,SCR_RGB_SIZE);
}
scr_preview *scr_preview_create(const uint8_t *game,size_t size,unsigned track,scr_status *out){
    scr_preview *p=NULL;scr_status status=SCR_BAD_ARGUMENT;scr_physics physics;uint8_t *g;size_t consumed;unsigned i,fuel;
    if(out)*out=status;
    if(!game || track>=8u)return NULL;
    if(size<SCR_DATA_SIZE){if(out)*out=SCR_BAD_SIZE;return NULL;}
    p=calloc(1,sizeof(*p));if(!p){status=SCR_NO_MEMORY;goto end;}
    p->game=malloc(SCR_DATA_SIZE);p->background=malloc(SCR_PLANAR_SIZE);p->planar=malloc(SCR_PLANAR_SIZE);p->rgb=malloc(SCR_RGB_SIZE);
    if(!p->game || !p->background || !p->planar || !p->rgb){status=SCR_NO_MEMORY;goto fail;}
    g=p->game;memcpy(g,game,SCR_DATA_SIZE);memset(g+0xd3f8,0,0xd6d0u-0xd3f8u);
    memcpy(g+0xd3f8,game+0x1176cu+g[0xe2d0],11);g[0xe333]=(uint8_t)track;g[0x4953c]=0;
    w16(g,0xd520,0x7f);g[0xd4dd]=0xba;
    g[0xe208]=9;g[0xe209]=9;g[0xe20a]=9;
    if(g[0x50479]>=12u){status=SCR_BAD_ARGUMENT;goto fail;}
    i=(unsigned)g[0x50479]+12u;g[0xe208u+i]=9;g[0xe220u+i]=0;g[0xe238u+i]=0;
    status=scr_physics_init(&physics,g,SCR_DATA_SIZE,0);if(status!=SCR_OK)goto fail;
    status=scr_physics_run(&physics,SCR_PHYSICS_MATRICES);if(status!=SCR_OK)goto fail;
    w16(g,0xd542,0x400);g[0xd499]=4;memcpy(g+0x53ea2,g+0x54fb8,5);g[0x53ea5]=0x3b;
    fuel=g[g[0xe2d0]?0xe32du:0xe32cu];if(!fuel)fuel=256;
    fuel%=100u;g[0xe320]=(uint8_t)((fuel/10u)*16u+fuel%10u);g[0xd495]=g[0xe320];
    g[0xd4b5]=g[0xe2cf];memset(g+0x3d6,0,128);
    g[0x4ab4a]=0;g[0x4b143]=0;g[0x4b144]=0;g[0xd4bc]=0x80;g[0x4f024]=0x40;g[0xd4d3]=0x80;
    scr_hud_colors(g,15,3);
    status=scr_decode_image(g+0x1d294,SCR_DATA_SIZE-0x1d294u,p->background,SCR_PLANAR_SIZE,&consumed);if(status!=SCR_OK)goto fail;
    g[0x5aab3]=g[0xe2d0]?8u:9u;g[0x5aab2]=g[0xe2d0]?4u:10u;
    g[0xd46e]=4;g[0x55cad]=g[0x52b9au+track];
    status=text(p,0x58);if(status!=SCR_OK)goto fail;
    g[0xd41b]=15;
    for(i=0;i<15u;++i){status=scr_hud_character(g,SCR_DATA_SIZE,p->background,SCR_PLANAR_SIZE,g[0x106aau+track*16u+i]);if(status!=SCR_OK)goto fail;}
    g[0xd46e]=0;scr_hud_colors(g,3,3);
    for(i=0;i<=0x3eu;i+=2u){g[0xd6d0u+i]=0x80;w16(g,0xd770u+0x78u+i,0x8000);}
    status=scr_track_init(&p->track,g,SCR_DATA_SIZE);if(status!=SCR_OK)goto fail;
    status=scr_track_expand(&p->track,track);if(status!=SCR_OK)goto fail;
    status=scr_track_build_grid(&p->track);if(status!=SCR_OK)goto fail;
    status=scr_bridge_update(&p->track,6,NULL,0,NULL);if(status!=SCR_OK)goto fail;
    status=scr_mountains_load(g,SCR_DATA_SIZE);if(status!=SCR_OK)goto fail;
    status=scr_visibility_init(&p->visibility,g,SCR_DATA_SIZE);if(status!=SCR_OK)goto fail;
    status=scr_farview_generate(&p->visibility,&p->track);if(status!=SCR_OK)goto fail;
    status=text(p,0x2c);if(status!=SCR_OK)goto fail;
    memcpy(p->planar,p->background,SCR_PLANAR_SIZE);status=redraw(p);if(status!=SCR_OK)goto fail;
    if(out)*out=SCR_OK;
    return p;
fail:scr_preview_destroy(p);p=NULL;
end:if(out)*out=status;return p;
}
void scr_preview_destroy(scr_preview *p){if(p){free(p->rgb);free(p->planar);free(p->background);free(p->game);free(p);}}
scr_status scr_preview_rotate(scr_preview *p,int direction){
    if(!p || (direction!=-1 && direction!=1))return SCR_BAD_ARGUMENT;
    p->game[0xd457]=(uint8_t)((unsigned)p->game[0xd457]+(direction<0?255u:1u));return redraw(p);
}
const uint8_t *scr_preview_rgb(const scr_preview *p){return p?p->rgb:NULL;}
const uint8_t *scr_preview_planar(const scr_preview *p){return p?p->planar:NULL;}
const uint8_t *scr_preview_background(const scr_preview *p){return p?p->background:NULL;}
const uint8_t *scr_preview_state(const scr_preview *p){return p?p->game:NULL;}
const scr_visibility *scr_preview_visibility(const scr_preview *p){return p?&p->visibility:NULL;}
unsigned scr_preview_angle(const scr_preview *p){return p?p->game[0xd457]&3u:0;}
#undef TRY
