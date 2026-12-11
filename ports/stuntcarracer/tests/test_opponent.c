#include "scr_opponent.h"
#include "scr_contact.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"opponent test %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void word(uint8_t *g,size_t p,uint16_t n){g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n;}
static uint16_t read_word(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void real_tracks(const char *path){
    uint8_t *original=malloc(SCR_DATA_SIZE),*g=malloc(SCR_DATA_SIZE);
    scr_visibility *v=malloc(sizeof(*v));FILE *file=fopen(path,"rb");unsigned track,ntsc,tick;
    CHECK(original&&g&&v&&file);CHECK(fread(original,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);
    CHECK(fgetc(file)==EOF);CHECK(fclose(file)==0);
    for(ntsc=0;ntsc<2u;++ntsc)for(track=0;track<8u;++track){
        scr_physics p;scr_track_context t;uint8_t first_segment,first_progress;
        memcpy(g,original,SCR_DATA_SIZE);memset(g+0xd3f8,0,0xe338u-0xd3f8u);
        memcpy(g+0xd3f8,original+0x1176c,11);g[0xe333]=(uint8_t)track;g[0x4953c]=0;g[0x50476]=0;
        CHECK(scr_physics_init(&p,g,SCR_DATA_SIZE,(int)ntsc)==SCR_OK);
        CHECK(scr_track_init(&t,g,SCR_DATA_SIZE)==SCR_OK);
        CHECK(scr_track_expand(&t,track)==SCR_OK);CHECK(scr_track_build_grid(&t)==SCR_OK);
        CHECK(scr_visibility_init(v,g,SCR_DATA_SIZE)==SCR_OK);
        g[0xe322]=0x80;g[0xe329]=(uint8_t)(track%9u);g[0xd41c]=g[0xe31b];g[0xd41d]=g[0xe31b];
        word(g,0xd40c,0x400);g[0xd4ed]=0x4c;g[0xd4a1]=0x80;
        CHECK(scr_contact_run(&p,SCR_CONTACT_CAMERA_TRANSFORM)==SCR_OK);
        CHECK(scr_opponent_initialize(&p,&t,v)==SCR_OK);
        g[0xd4c4]=0x80;g[0xd474]=0;first_segment=g[0xd41d];first_progress=g[0xd40c];
        for(tick=0;tick<600u;++tick){
            CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_LOGIC)==SCR_OK);
            CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_DISTANCE)==SCR_OK);
            CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_POSITIONING)==SCR_OK);
            CHECK(scr_opponent_setup(&t,v)==SCR_OK);
            CHECK(g[0xd41d]<g[0xe31a]);CHECK(g[0xd4ed]>=0x20u&&g[0xd4ed]<=0xe0u);
        }
        CHECK(g[0xd41d]!=first_segment||g[0xd40c]!=first_progress);
        printf("PASS opponent local controller: track%u %s, 600 steps\n",track,ntsc?"NTSC":"PAL");
    }
    free(v);free(g);free(original);
}
int main(int argc,char **argv){
    uint8_t *g=calloc(SCR_DATA_SIZE,1);scr_physics p;scr_track_context t;uint8_t *saved=malloc(SCR_DATA_SIZE);
    CHECK(g&&saved);CHECK(scr_physics_init(&p,g,SCR_DATA_SIZE,0)==SCR_OK);CHECK(scr_track_init(&t,g,SCR_DATA_SIZE)==SCR_OK);
    CHECK(scr_opponent_run(NULL,&t,SCR_OPPONENT_LOGIC)==SCR_BAD_ARGUMENT);
    CHECK(scr_opponent_setup(NULL,NULL)==SCR_BAD_ARGUMENT);CHECK(scr_opponent_initialize(NULL,&t,NULL)==SCR_BAD_ARGUMENT);
    CHECK(scr_opponent_visibility(NULL,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);
    CHECK(scr_opponent_visibility(g,0)==SCR_BAD_SIZE);g[0xe31a]=1;
    p.size=0;CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_LOGIC)==SCR_BAD_SIZE);
    CHECK(scr_opponent_initialize(&p,&t,NULL)==SCR_BAD_SIZE);p.size=SCR_DATA_SIZE;
    g[0xe31a]=101;CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_LOGIC)==SCR_BAD_TRACK);g[0xe31a]=1;
    g[0xe329]=32;CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_LOGIC)==SCR_BAD_TRACK);g[0xe329]=0;
    CHECK(scr_opponent_run(&p,&t,(scr_opponent_operation)99)==SCR_BAD_ARGUMENT);
    g[0x4953c]=0x80;memcpy(saved,g,SCR_DATA_SIZE);
    CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_LOGIC)==SCR_BAD_ARGUMENT);
    CHECK(scr_opponent_visibility(g,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);CHECK(!memcmp(g,saved,SCR_DATA_SIZE));g[0x4953c]=0;
    g[0x49569]=0xff;word(g,0xd512,0x40);CHECK(scr_opponent_visibility(g,SCR_DATA_SIZE)==SCR_OK);
    CHECK(g[0x49569]==0&&read_word(g,0xd512)==0x40);
    g[0xd3fc]=120;g[0xd3fd]=3;g[0xd444]=0x80;
    CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_TARGET_SPEED)==SCR_OK);CHECK(read_word(g,0xd4f0)==0x378);
    g[0xd4c0]=1;CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_TARGET_SPEED)==SCR_OK);CHECK(read_word(g,0xd4f0)==0x35f);
    g[0xd444]=0;CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_TARGET_SPEED)==SCR_OK);CHECK(read_word(g,0xd4f0)==0);
    g[0xd4c4]=0x80;g[0xd444]=0x80;g[0xd47e]=0x80;g[0xd4f7]=30;g[0xd539]=4;
    word(g,0xd4ee,0x1000);word(g,0xd630,0x800);g[0xd44f]=250;g[0xd450]=1;
    CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_COLLISION)==SCR_OK);
    CHECK(g[0xd446]==0x80&&g[0xd4eb]==0x80);CHECK(read_word(g,0xd658)==0x403);
    CHECK(g[0xd44f]==255&&g[0xd450]==15&&g[0xd451]==14&&g[0xd454]==0x80);
    word(g,0xd666,100);word(g,0xd668,140);word(g,0xd66a,120);
    CHECK(scr_opponent_run(&p,&t,SCR_OPPONENT_FOOTPRINT)==SCR_OK);
    CHECK(read_word(g,0xd864)==180&&read_word(g,0xd868)==220&&read_word(g,0xd866)==180&&read_word(g,0xd86a)==220);
    free(saved);free(g);if(argc==2)real_tracks(argv[1]);else CHECK(argc==1);
    puts("Opponent bounds, local-only policy, speed, collision and footprint checks passed");return 0;
}
