#include "scr_league.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"league test %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void synthetic(void) {
    uint8_t *g=calloc(SCR_DATA_SIZE,1),state[SCR_LEAGUE_STATE_BYTES],before[SCR_LEAGUE_STATE_BYTES];
    unsigned i;CHECK(g);
    CHECK(scr_league_initialize_tables(NULL,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);
    CHECK(scr_league_initialize_tables(g,SCR_DATA_SIZE-1u)==SCR_BAD_SIZE);
    CHECK(scr_league_initialize_tables(g,SCR_DATA_SIZE)==SCR_OK);
    for(i=0;i<12u;++i){CHECK(g[0xe30eu+i]==i);CHECK(g[0xe336u+i]==10u);g[0xe2c2u+i]=(uint8_t)i;}
    CHECK(scr_league_export_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_OK);
    memcpy(before,state,sizeof(before));state[12]=12;
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_BAD_ARGUMENT);
    CHECK(!memcmp(before,g+0xe2b6,sizeof(before)));
    memcpy(state,before,sizeof(state));state[13]=state[12];
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_BAD_ARGUMENT);
    CHECK(!memcmp(before,g+0xe2b6,sizeof(before)));
    memcpy(state,before,sizeof(state));state[24]=4;
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_BAD_ARGUMENT);
    CHECK(!memcmp(before,g+0xe2b6,sizeof(before)));
    memcpy(state,before,sizeof(state));state[25]=11;
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_BAD_ARGUMENT);
    CHECK(!memcmp(before,g+0xe2b6,sizeof(before)));
    memcpy(state,before,sizeof(state));state[26]=1;
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_BAD_ARGUMENT);
    CHECK(!memcmp(before,g+0xe2b6,sizeof(before)));
    memcpy(state,before,sizeof(state));state[24]=3;state[26]=11;
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state))==SCR_OK);
    CHECK(g[0xe2ce]==3&&g[0xe2d0]==11);
    CHECK(scr_league_import_state(g,SCR_DATA_SIZE,state,sizeof(state)-1u)==SCR_BAD_SIZE);
    g[0x4953c]=0x40;CHECK(scr_league_initialize_tables(g,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);
    free(g);
}
static void career(const char *path) {
    uint8_t *g=malloc(SCR_DATA_SIZE);FILE *file=fopen(path,"rb");unsigned season;
    CHECK(g&&file);CHECK(fread(g,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);CHECK(fgetc(file)==EOF);CHECK(fclose(file)==0);
    g[0x4953c]=0;CHECK(scr_league_new_career(g,SCR_DATA_SIZE)==SCR_OK);
    for(season=0;season<4u;++season) {
        unsigned round,played=0;int complete=0;scr_league_season result;
        CHECK(g[0xe2ce]==season);CHECK(scr_league_begin_season(g,SCR_DATA_SIZE)==SCR_OK);
        for(round=0;round<6u;++round) {
            scr_league_pair pair;CHECK(scr_league_next_pairing(g,SCR_DATA_SIZE,&pair)==SCR_OK);
            CHECK(pair.human==11&&pair.division==season&&pair.race==round&&pair.track<8u);
            if(pair.human_race){++played;CHECK(pair.opponent<11);CHECK(g[0xe329]==pair.opponent);}
            CHECK(scr_league_resolve_round(g,SCR_DATA_SIZE,pair.human_race?0x40u:0)==SCR_OK);
            CHECK(scr_league_advance_round(g,SCR_DATA_SIZE,&complete)==SCR_OK);
            CHECK(complete==(round==5u));
        }
        CHECK(played==4u);CHECK(g[0xe335]==0&&g[0x5047b]==6);
        {unsigned i;for(i=0;i<12u;++i)CHECK(g[0xe2f6u+i]==4u);}
        CHECK(g[0xe2deu+11u]==4u);
        CHECK(scr_league_finish_season(g,SCR_DATA_SIZE,&result)==SCR_OK);
        CHECK(result.previous_division==season);
        if(season<3u){CHECK(!result.championship&&g[0xe2ce]==season+1u);}
        else{CHECK(result.championship&&result.super_league&&g[0xe2ce]==0&&g[0xe2d0]==11);}
    }
    /* loadPlayerConfiguration's narrow data reset preserves a career and IDs. */
    {uint8_t save[SCR_LEAGUE_STATE_BYTES];uint8_t player=g[0x50479];
        memcpy(save,g+0xe2b6,sizeof(save));g[0xe32c]=75;g[0xe32d]=40;
        CHECK(scr_league_load_player(g,SCR_DATA_SIZE)==SCR_OK);
        CHECK(!memcmp(save,g+0xe2b6,sizeof(save))&&g[0x50479]==player);
        CHECK(g[0xe320]==0x40&&g[0xd495]==0x40);
        CHECK(g[0xe208u+23u]==0&&g[0xe220u+23u]==0&&g[0xe238u+23u]==0);
    }
    free(g);puts("Four complete local seasons passed: 24 rounds, 16 human races, promotion and super league");
}
int main(int argc,char **argv) {
    synthetic();if(argc==2)career(argv[1]);else CHECK(argc==1);
    puts("League boundaries and native season progression passed");return 0;
}
