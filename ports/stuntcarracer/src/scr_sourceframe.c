/* Original processGameFrame .continueSetup, source13829..13898, tag1.1. */
#include "scr_sourceframe.h"
#include "scr_segmentview.h"
#include "scr_farview.h"
#include "scr_background.h"
#include "scr_trackdraw.h"
#include "scr_opponentdraw.h"
#include <string.h>

static uint16_t get(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void put(uint8_t *g,size_t p,uint16_t n){g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n;}
static void pointer(scr_visibility *v){uint32_t p=SCR_VIS_EDGE_BASE+(uint32_t)v->edge_used;uint8_t *g=v->data;g[0x59a44]=(uint8_t)(p>>24);g[0x59a45]=(uint8_t)(p>>16);g[0x59a46]=(uint8_t)(p>>8);g[0x59a47]=(uint8_t)p;}
#define STEP(expression) do{scr_status status=(expression);if(status!=SCR_OK)return status;}while(0)
static scr_status advance(scr_track_context *track,int previous){uint8_t segment;return scr_track_advance(track,previous,&segment);}
static scr_status transform(scr_visibility *v,scr_track_context *track){
    STEP(scr_segmentview_transform(v,track));return scr_visibility_process_visibility(v);
}
scr_status scr_sourceframe_produce(scr_visibility *v,scr_track_context *track){
    uint8_t *g;
    if(!v||!track||!v->data||v->data!=track->data)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE||track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=v->data;if(g[0x4953c])return SCR_BAD_ARGUMENT;
    g[0xd514]=0x80;g[0xd516]=0x80;g[0xd485]=g[0xd41c];g[0xd4c5]=0;
    if(g[0xd40e]&0x80u){STEP(advance(track,0));g[0xd40e]=0;}
    if(!g[0xd40e]){STEP(advance(track,1));if(g[0xd485]==g[0xd4a6])put(g,0xd512,0);STEP(advance(track,0));}
    STEP(transform(v,track));STEP(scr_visibility_process_render_data(v));STEP(scr_visibility_process_segments(v));
    g[0xd460]=0;g[0xd4c5]=4;STEP(scr_visibility_shift(v));STEP(advance(track,0));
    STEP(transform(v,track));STEP(scr_visibility_generate_edges(v));STEP(scr_visibility_shift(v));
    g[0xd47f]=1;STEP(advance(track,0));STEP(transform(v,track));STEP(scr_visibility_generate_edges(v));
    STEP(scr_visibility_shift(v));STEP(advance(track,0));put(g,0x5ac2c,get(g,0x59a48));
    put(g,0x579fc,get(g,0xd9a0));put(g,0x579fe,get(g,0xd9a2));
    STEP(scr_farview_transform(v));STEP(scr_visibility_draw_far_lines(v));
    if(!(g[0xe322]&0x80u))put(g,0xd512,0xffff);
    return SCR_OK;
}
typedef struct{scr_visibility *v;scr_trackdraw draw;scr_opponentdraw opponent;} composition;
static scr_status project(scr_opponentdraw *opponent,uint16_t index,uint16_t pair,void *user){
    composition *c=user;(void)opponent;return scr_visibility_update_coordinate(c->v,&index,pair);
}
static scr_status edge(scr_opponentdraw *opponent,uint16_t from,uint16_t to,void *user){
    composition *c=user;(void)opponent;return scr_visibility_line(c->v,from,to);
}
static scr_status quad(scr_opponentdraw *opponent,const uint32_t handles[4],uint8_t color,void *user){
    composition *c=user;(void)opponent;c->draw.edge_used=c->v->edge_used;
    c->draw.track_rendering_enable=c->v->data[0xd438];return scr_trackdraw_quad(&c->draw,handles,color);
}
static void queue_to_game(scr_visibility *v,const scr_scene_source_queue *q){
    uint8_t *g=v->data;put(g,0x59a48,q->queue_offset);put(g,0xd51e,q->minimum_offset);
    put(g,0x5b3e6,q->current_offset);put(g,0x5b3e8,q->barrier_offset);put(g,0xd512,q->opponent_offset);
}
static scr_status dispatch(scr_scene_source_queue *q,scr_scene_draw_operation operation,void *user){
    composition *c=user;scr_status status;queue_to_game(c->v,q);
    if(operation==SCR_SCENE_OPPONENT){status=scr_opponentdraw_render(&c->opponent);}
    else{c->draw.edge_used=c->v->edge_used;status=scr_trackdraw_queue(q,operation,&c->draw);c->v->edge_used=c->draw.edge_used;pointer(c->v);}
    queue_to_game(c->v,q);return status;
}
scr_status scr_sourceframe_draw(scr_visibility *v,uint8_t *planar,size_t capacity,size_t *pixels){
    composition c;scr_scene_source_queue q;uint8_t *g;uint16_t saved;
    if(!v||!v->data||!planar)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE||capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    g=v->data;if(g[0x4953c])return SCR_BAD_ARGUMENT;
    saved=get(g,0x59a48);STEP(scr_background_horizon(v,planar,capacity));STEP(scr_background_mountains(v,planar,capacity));put(g,0x59a48,saved);
    g[0x49569]=0; /* updateOpponentVisibility: local-game branch */
    memset(&c,0,sizeof(c));c.v=v;c.draw.edges=v->edges;c.draw.edges_size=sizeof(v->edges);c.draw.edge_used=v->edge_used;
    c.draw.edge_base=SCR_VIS_EDGE_BASE;c.draw.planar=planar;c.draw.planar_size=capacity;c.draw.game=g;c.draw.game_size=v->size;
    c.opponent.game=g;c.opponent.size=v->size;c.opponent.queue=v->queue;c.opponent.queue_size=sizeof(v->queue);
    c.opponent.project=project;c.opponent.edge=edge;c.opponent.quad=quad;c.opponent.user=&c;
    STEP(scr_visibility_queue_state(v,&q));STEP(scr_scene_source_far(&q,dispatch,&c));queue_to_game(v,&q);
    q.queue_offset=q.far_offset;STEP(scr_scene_source_near(&q,dispatch,&c));queue_to_game(v,&q);
    if(pixels)*pixels=c.draw.pixels;
    return SCR_OK;
}
scr_status scr_sourceframe_render(scr_visibility *v,scr_track_context *track,uint8_t *planar,size_t capacity,size_t *pixels){
    STEP(scr_sourceframe_produce(v,track));return scr_sourceframe_draw(v,planar,capacity,pixels);
}
#undef STEP
