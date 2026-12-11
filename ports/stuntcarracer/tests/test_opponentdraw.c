#include "scr_opponentdraw.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {unsigned projects,edges,quads;uint8_t colors[10];int fail;} counts;
static void w16(uint8_t *g,size_t p,unsigned v){g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static unsigned r16(const uint8_t *g,size_t p){return ((unsigned)g[p]<<8)|g[p+1];}
static scr_status project(scr_opponentdraw *c,uint16_t i,uint16_t pair,void *user){
    static const unsigned index[4]={0xf4,0xf8,0xf6,0xfa},offset[4]={10,14,16,20};counts *n=user;
    (void)c;assert(n->projects<4 && i==index[n->projects] && pair==offset[n->projects]);++n->projects;return SCR_OK;
}
static scr_status edge(scr_opponentdraw *c,uint16_t from,uint16_t to,void *user){
    counts *n=user;assert(from>=0x100 && from<=0x11e && to>=0x100 && to<=0x11e);
    assert(r16(c->game,0x59a48)>=0x5f0 && r16(c->game,0x59a48)<=0x66c);++n->edges;return SCR_OK;
}
static scr_status quad(scr_opponentdraw *c,const uint32_t handles[4],uint8_t color,void *user){
    counts *n=user;unsigned i;assert(c->game[0xd438]==0x80 && n->quads<10);
    for(i=0;i<4;++i)assert(handles[i]==0x1000);
    n->colors[n->quads++]=color;return n->fail?SCR_BAD_ARGUMENT:SCR_OK;
}
int main(void){
    static const uint8_t colors[10]={5,0,0,12,12,10,15,9,0,0};
    uint8_t *game=calloc(SCR_DATA_SIZE,1),queue[0x670]={0};counts n={0};scr_opponentdraw c;
    unsigned i;assert(game);c=(scr_opponentdraw){game,SCR_DATA_SIZE,queue,sizeof(queue),project,edge,quad,&n};
    for(i=0x5f0;i<sizeof(queue);i+=4)w16(queue,i+2u,0x1000);
    w16(game,0xd538,10);w16(game,0xd4ec,28);w16(game,0x59a48,0x1234);
    assert(scr_opponentdraw_render(&c)==SCR_OK);
    assert(n.projects==4 && n.edges==32 && n.quads==10 && !memcmp(colors,n.colors,sizeof(colors)));
    assert(!game[0xd438] && r16(game,0x59a48)==0x1234 && game[0x57d75]==2);
    n=(counts){0};game[0xd4ba]=1;
    assert(scr_opponentdraw_render(&c)==SCR_OK && n.quads==9 && n.colors[0]==0);
    n=(counts){0};game[0xd4b8]=0x80;
    assert(scr_opponentdraw_render(&c)==SCR_OK && !n.projects && !n.quads);
    game[0xd4b8]=0;w16(game,0xd538,9);
    assert(scr_opponentdraw_render(&c)==SCR_OK && !n.projects);
    w16(game,0xd538,3200);assert(scr_opponentdraw_render(&c)==SCR_OK && !n.projects);
    w16(game,0xd538,10);game[0xd4ba]=0;game[0x57d75]=7;
    for(i=0x5f0;i<sizeof(queue);i+=4)queue[i]=1;
    assert(scr_opponentdraw_render(&c)==SCR_OK && !n.quads && game[0x57d75]==7);
    for(i=0x5f0;i<sizeof(queue);i+=4)queue[i]=0;
    n=(counts){0};n.fail=1;assert(scr_opponentdraw_render(&c)==SCR_BAD_ARGUMENT);
    assert(!game[0xd438] && r16(game,0x59a48)==0x1234);
    c.edge=NULL;c.project=NULL;assert(scr_opponentdraw_prepare(&c)==SCR_BAD_ARGUMENT);
    n=(counts){0};assert(scr_opponentdraw_render_prepared(&c)==SCR_OK);
    assert(!n.projects && !n.edges && n.quads==10 && r16(game,0x59a48)==0x1234);
    c.size=0;assert(scr_opponentdraw_prepare(&c)==SCR_BAD_SIZE);
    assert(scr_opponentdraw_render(NULL)==SCR_BAD_ARGUMENT);
    free(game);puts("opponent draw tests passed");return 0;
}
