#include "scr_visibility.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void word(uint8_t *g,size_t p,uint16_t value){g[p]=(uint8_t)(value>>8);g[p+1u]=(uint8_t)value;}
static uint16_t readword(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
int main(void){
    uint8_t *game=calloc(SCR_DATA_SIZE,1);scr_visibility *v=malloc(sizeof(*v));
    const uint8_t *record;size_t length;uint32_t handle;scr_scene_source_queue queue;unsigned i;
    assert(game&&v);assert(scr_visibility_init(v,game,SCR_DATA_SIZE)==SCR_OK);
    memset(v->queue,0x55,sizeof(v->queue));assert(scr_visibility_clear(v)==SCR_OK);
    for(i=0;i<7;++i){assert(v->queue[i*4u]==0x80);assert(v->queue[i*4u+1u]==0);}
    assert(v->queue[28]==0x55&&v->queue[30]==0&&readword(game,0x59a48)==32);
    word(game,0xd8b0,10);word(game,0xd9f0,20);word(game,0xd8b2,10);word(game,0xd9f2,10);
    assert(scr_visibility_line(v,0,2)==SCR_OK);assert(v->edge_used==30);
    handle=((uint32_t)v->queue[33]<<16)|((uint32_t)v->queue[34]<<8)|v->queue[35];
    assert(handle==SCR_VIS_EDGE_BASE);assert(scr_visibility_edge(v,handle,&record,&length)==SCR_OK);
    assert(length==30&&readword(record,0)==20&&readword(record,2)==10);
    for(i=0;i<10;++i)assert(readword(record,8u+i*2u)==10);
    assert(readword(record,28)==0x8000);assert(scr_visibility_edge(v,handle+1u,&record,&length)==SCR_BAD_ARGUMENT);
    v->edge_used=SCR_VIS_EDGE_LIMIT;assert(scr_visibility_line(v,0,2)==SCR_OK);
    assert(v->queue[32]==0x80&&v->queue[33]==0&&v->edge_used==SCR_VIS_EDGE_LIMIT);
    assert(scr_visibility_line(v,1,2)==SCR_BAD_ARGUMENT);
    assert(scr_visibility_clear(v)==SCR_OK);game[0xd485]=79;game[0xd459]=8;game[0xd460]=4;
    for(i=0;i<240;i+=2)word(game,0xd770+i,0x8000);
    assert(scr_visibility_process_visibility(v)==SCR_OK);
    for(i=0;i<240;i+=2){word(game,0xd8b0+i,0xffff);word(game,0xd9f0+i,0xffff);}
    assert(scr_visibility_process_render_data(v)==SCR_OK);
    for(i=32;i<48;i+=4)assert(v->queue[i]==0x80&&v->queue[i+1u]==0);
    assert(readword(game,0x59a48)==32);assert(scr_visibility_queue_state(v,&queue)==SCR_OK);
    assert(queue.records==v->queue&&queue.records_size==0x660&&queue.queue_offset==32);
    game[0xd485]=80;assert(scr_visibility_process_visibility(v)==SCR_BAD_TRACK);
    assert(scr_visibility_init(v,game,SCR_DATA_SIZE-1u)==SCR_BAD_SIZE);
    free(v);free(game);return 0;
}
