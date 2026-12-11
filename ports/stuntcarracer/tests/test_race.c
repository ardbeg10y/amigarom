#include "scr_race.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(test) do {if(!(test)){fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#test);exit(1);}}while(0)
static void reset(uint8_t *g) {
    memset(g,0,SCR_DATA_SIZE);g[0xe31a]=8;g[0xd41c]=1;g[0xd41d]=2;g[0xd499]=4;
}
int main(void) {
    uint8_t *g=calloc(SCR_DATA_SIZE,1);scr_race race;scr_race_events events;unsigned i;
    CHECK(g);CHECK(scr_race_init(NULL,g,SCR_DATA_SIZE,0)==SCR_BAD_ARGUMENT);
    CHECK(scr_race_init(&race,g,SCR_DATA_SIZE-1,0)==SCR_BAD_SIZE);
    CHECK(scr_race_init(&race,g,SCR_DATA_SIZE,0)==SCR_OK && race.timestep==39 && race.frame_multiplier==6);
    reset(g);g[0xd4cc]=10;g[0xd4a9]=3;
    CHECK(scr_race_frame(&race,&events)==SCR_OK);
    CHECK(g[0xd4c9]==1 && g[0xd4cf]==39 && g[0xd4cd]==0xff && g[0xd4cc]==7);
    g[0xd4cf]=240;CHECK(scr_race_frame(&race,&events)==SCR_OK);
    CHECK(g[0xd4cf]==23 && g[0xd4cd]==0 && g[0xe238]==0x42);
    reset(g);g[0xe220]=0x59;g[0xe238]=0x99;g[0xd420]=1;
    CHECK(scr_race_increment_timer(&race,0,1,&events)==SCR_OK);
    CHECK(g[0xe208]==1 && !g[0xe220] && !g[0xe238]);
    CHECK(events.count==1 && events.event[0].kind==SCR_RACE_LAP_TIME);
    g[0xe208]=9;g[0xe220]=0x59;g[0xe238]=0x99;
    CHECK(scr_race_increment_timer(&race,0,1,&events)==SCR_OK && g[0xe208]==9);
    reset(g);
    for(i=0;i<5u;++i){
        const uint8_t frames[5]={0,2,7,8,9},expected[5]={0x14,0x28,0x98,0x12,0x27};
        g[0xe238]=0;g[0xe220]=0;g[0xe208]=0;g[0xd4a9]=frames[i];g[0xd4cd]=0;
        CHECK(scr_race_update_lap(&race,0,&events)==SCR_OK && g[0xe238]==expected[i]);
    }
    CHECK(scr_race_update_lap(&race,24,&events)==SCR_BAD_ARGUMENT);
    reset(g);g[0xe332]=5;g[0xd41c]=5;
    CHECK(scr_race_check_lap(&race,0,&events)==SCR_OK);
    CHECK(g[0xd420]==1 && g[0xd41e]==0x80);
    CHECK(events.count==4 && events.event[3].kind==SCR_RACE_DIGIT && events.event[3].d0==1);
    CHECK(events.event[3].horizontal_offset==2 && events.event[3].y_offset==2);
    CHECK(!g[0xd46d] && !g[0xd46e] && !g[0xe208] && !g[0xe220] && !g[0xe238]);
    g[0xe31d]=3;g[0xd41c]=3;
    CHECK(scr_race_check_lap(&race,0,&events)==SCR_OK && !g[0xd41e] && !events.count);
    reset(g);g[0xd420]=4;g[0xd421]=3;g[0xd4b2]=0x40;
    CHECK(scr_race_check_completion(&race,&events)==SCR_OK);
    CHECK(g[0xd4af]==4 && g[0xd46c]==0x2c && g[0xd4de]==7 && g[0x4ff5b]==0x54 && g[0xd4b4]==0x40);
    reset(g);g[0xd420]=3;g[0xd421]=4;
    CHECK(scr_race_check_completion(&race,&events)==SCR_OK);
    CHECK(g[0xd4af]==4 && g[0xd4de]==0x0b && g[0x4ff5b]==0x1c && g[0xd4b4]==0x80);
    reset(g);g[0xd46c]=5;
    CHECK(scr_race_blink(&race,&events)==SCR_OK && g[0xd46c]==5 && g[0xd488]==1);
    g[0xd4df]=1;CHECK(scr_race_blink(&race,&events)==SCR_OK && g[0xd46c]==4);
    g[0xd46c]=1;CHECK(scr_race_blink(&race,&events)==SCR_OK && g[0xd46c]==0x80 && g[0xd46f]==0x80);
    reset(g);g[0xd473]=1;g[0xd4a9]=5;
    CHECK(scr_race_damage(&race,&events)==SCR_OK && !g[0xd473] && !events.count);
    g[0xd473]=0xff;g[0xd4a9]=3;
    CHECK(scr_race_damage(&race,&events)==SCR_OK);
    CHECK(g[0xd473]==0xfc && g[0x52fdb]==17 && g[0xd015]==28);
    CHECK(events.count==2 && events.event[0].kind==SCR_RACE_EXISTING_HOLE && events.event[1].d0==4);
    reset(g);g[0xd454]=0x80;g[0xd44f]=0x10;g[0xd450]=0x20;g[0xd451]=0x30;
    g[0xd53a]=0x14;g[0xe2cf]=3;
    CHECK(scr_race_damage(&race,&events)==SCR_OK);
    CHECK(g[0xd4b6]==0x24 && g[0xe2cf]==2 && g[0xd473]==0xff && !g[0xd454]);
    CHECK(events.gaps&SCR_RACE_GAP_DAMAGE_PIXEL_FEEDBACK);
    CHECK(events.count==3 && events.event[0].kind==SCR_RACE_DAMAGE_FEEDBACK && events.event[1].kind==SCR_RACE_NEW_HOLE && events.event[2].d0==5);
    CHECK(scr_race_init(&race,g,SCR_DATA_SIZE,1)==SCR_OK && race.timestep==34 && race.frame_multiplier==7);
    reset(g);g[0xd454]=1;CHECK(scr_race_damage(&race,&events)==SCR_OK && g[0x52fdb]==20);
    free(g);puts("Race throttle, BCD lap timers, crossings, completion and damage/timer checks passed");return 0;
}
