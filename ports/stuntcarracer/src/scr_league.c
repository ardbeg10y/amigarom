/* Vesuri/StuntCarRacer.s tag1.1: local league data paths, C11/native pointers. */
#include "scr_league.h"
#include "scr_physics.h"
#include <string.h>

static scr_status valid(const uint8_t *g,size_t size) {
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(g[0x4953c])return SCR_BAD_ARGUMENT;
    return SCR_OK;
}
static int signed8(uint8_t v){return v<128u?(int)v:(int)v-256;}
static scr_status random_byte(uint8_t *g,uint8_t *result) {
    scr_physics p;uint16_t value;scr_status status=scr_physics_init(&p,g,SCR_DATA_SIZE,0);
    if(status==SCR_OK)status=scr_physics_random(&p,&value);
    if(status==SCR_OK)*result=(uint8_t)value;
    return status;
}
#define TRY(call) do{scr_status status=(call);if(status!=SCR_OK)return status;}while(0)
scr_status scr_league_initialize_tables(uint8_t *g,size_t size) {
    unsigned i;TRY(valid(g,size));
    g[0xe335]=0;g[0x49567]=0;g[0x49572]=0;g[0x49573]=0;
    for(i=0;i<60u;++i)g[0xe2deu+i]=0;
    for(i=0;i<12u;++i){g[0xe30eu+i]=(uint8_t)i;g[0xe336u+i]=10;}
    return SCR_OK;
}
scr_status scr_league_game_configuration(uint8_t *g,size_t size) {
    uint8_t base;TRY(valid(g,size));
    if(g[0x50476]) {
        if(g[0x50476]>7u)return SCR_BAD_ARGUMENT;
        base=(uint8_t)(11u-g[0x50476]);g[0xd557]=12;
    } else {
        if(g[0xd45f]>=4u)return SCR_BAD_ARGUMENT;
        base=g[0x4c442u+g[0xd45f]];
        if(base>9u)return SCR_BAD_ARGUMENT;
        g[0xd557]=(uint8_t)(base+3u);
    }
    g[0xd559]=base;return SCR_OK;
}
scr_status scr_league_configure_players(uint8_t *g,size_t size) {
    unsigned race,first,second;TRY(scr_league_game_configuration(g,size));
    race=g[0xe335];
    if(g[0x50476]) {
        if(race>11u||g[0x50477]>11u)return SCR_BAD_ARGUMENT;
        first=11u-race;second=g[0x50477];g[0x50479]=(uint8_t)first;
    } else {
        if(race>=6u)return SCR_BAD_ARGUMENT;
        first=(unsigned)g[0xd559]+g[0x4c4c8u+race];
        second=(unsigned)g[0xd559]+g[0x4c4ceu+race];
        if(first>=12u||second>=12u)return SCR_BAD_ARGUMENT;
        first=g[0xe2c2u+first];second=g[0xe2c2u+second];g[0x50479]=11;
    }
    if(first>=12u||second>=12u)return SCR_BAD_ARGUMENT;
    g[0xe327]=(uint8_t)first;g[0xe328]=(uint8_t)second;return SCR_OK;
}
scr_status scr_league_handicap(uint8_t *g,size_t size) {
    uint8_t random,flags,first,second,winner,other;TRY(valid(g,size));
    first=g[0xe327];second=g[0xe328];if(first>=12u||second>=12u||g[0x50479]>=12u)return SCR_BAD_ARGUMENT;
    TRY(random_byte(g,&random));g[0xd4f7]=random>=0xa0u?0x40u:0;
    ++g[0xe2f6u+second];++g[0xe2f6u+first];flags=g[0xd4b4];
    if(second==g[0x50479])g[0xd4f7]=flags;
    else if(first==g[0x50479])g[0xd4f7]=(uint8_t)(flags^0xc0u);
    else if(g[0xe2d2u+first]>=g[0xe2d2u+second]) {
        int flip=g[0xe2d2u+first]!=g[0xe2d2u+second];
        if(!flip){TRY(random_byte(g,&random));flip=(random&1u)==0;}
        if(flip)g[0xd4f7]^=0xc0u;
    }
    flags=g[0xd4f7];winner=(flags&0x80u)?first:second;
    other=(flags&0x40u)?first:second;g[0xd419]=winner;g[0xd418]=other;
    ++g[0xe2deu+winner];++g[0xe2eau+other];
    if(g[0xd45f]==g[0xe2ce]){g[0xe326]=other;g[0xe325]=winner;}
    return SCR_OK;
}
scr_status scr_league_sort(uint8_t *g,size_t size) {
    unsigned i,passes=0;uint8_t random;TRY(scr_league_game_configuration(g,size));
    for(i=g[0xd559];i<g[0xd557];++i) {
        unsigned player=g[0xe2c2u+i];if(player>=12u)return SCR_BAD_ARGUMENT;
        g[0xe30eu+i]=(uint8_t)player;
        g[0xe302u+player]=(uint8_t)((unsigned)g[0xe2deu+player]*2u+g[0xe2eau+player]);
    }
    do {
        g[0xd419]=0;
        for(i=g[0xd559];i+1u<g[0xd557];++i) {
            unsigned first=g[0xe30eu+i],second=g[0xe30eu+i+1u];int swap;
            g[0xd418]=(uint8_t)i;
            swap=signed8(g[0xe302u+first])<signed8(g[0xe302u+second]);
            if(g[0xe302u+first]==g[0xe302u+second]) {
                swap=signed8(g[0xe2deu+first])<signed8(g[0xe2deu+second]);
                if(g[0xe2deu+first]==g[0xe2deu+second]) {
                    if(g[0x50476])swap=first<second;
                    else{TRY(random_byte(g,&random));swap=(random&1u)!=0;}
                }
            }
            if(swap){g[0xd41a]=(uint8_t)second;g[0xe30eu+i]=(uint8_t)second;
                g[0xe30eu+i+1u]=(uint8_t)first;++g[0xd419];}
        }
        /* A corrupt nonconvergent input must not trap a native task forever. */
        if(++passes>100000u)return SCR_BAD_ARGUMENT;
    }while(g[0xd419]);
    return SCR_OK;
}
scr_status scr_league_random_results(uint8_t *g,size_t size) {
    unsigned i,division;uint8_t random;TRY(valid(g,size));
    for(i=12u;i>0;--i){TRY(random_byte(g,&random));g[0xe2d2u+i-1u]=(uint8_t)((random&63u)+g[0x4c3f4u+i-1u]);}
    for(division=0;division<4u;++division) {
        g[0xd45f]=(uint8_t)division;
        if(g[0x50476]&&division!=g[0xe2ce])continue;
        TRY(scr_league_configure_players(g,size));TRY(scr_league_handicap(g,size));TRY(scr_league_sort(g,size));
    }
    return SCR_OK;
}
scr_status scr_league_finish_season(uint8_t *g,size_t size,scr_league_season *result) {
    unsigned i,base,limit,human;uint8_t winner,relegated;TRY(valid(g,size));
    if(g[0x50476]||g[0xe2ce]>=4u||g[0x50479]>=12u)return SCR_BAD_ARGUMENT;
    for(i=0;i<12u;++i)if(g[0xe30eu+i]>=12u)return SCR_BAD_ARGUMENT;
    /* displayPostRaceStandings enters through the division-header setup. */
    g[0xd45f]=g[0xe2ce];
    human=g[0x50479];g[0x4acf6]=0x80;
    memcpy(g+0xe2c2,g+0xe30e,12);TRY(scr_league_game_configuration(g,size));
    base=g[0xd559];limit=g[0xd557];winner=g[0xe30eu+base];relegated=g[0xe30eu+limit-1u];
    g[0xd416]=1;
    if((base!=0u||g[0xe30e]==human)&&!(base==0u&&g[0xe30e]==human&&g[0xe2d0])) {
        if(winner==human)g[0x4acf6]=(uint8_t)human;
    }
    if(result){memset(result,0,sizeof(*result));result->previous_division=g[0xe2ce];
        result->winner=winner;result->relegated=relegated;result->championship=g[0xe30e]==human;}
    for(i=3u;i>0;--i) {
        uint8_t swap;g[0xd45f]=(uint8_t)(i-1u);TRY(scr_league_game_configuration(g,size));base=g[0xd559];
        if(base==0u)return SCR_BAD_ARGUMENT;
        swap=g[0xe2c2u+base];g[0xe2c2u+base]=g[0xe2c2u+base-1u];g[0xe2c2u+base-1u]=swap;
    }
    g[0xd45f]=0xff;
    if(g[0xe30e]==human) {
        if(!g[0xe2d0]) {
            g[0xe2d0]=(uint8_t)human;for(i=0;i<12u;++i)g[0xe2c2u+i]=(uint8_t)i;
            g[0xe2ce]=0;
        }
        g[0xe2cf]=10;
    } else {
        for(i=12u;i>0;--i)if(g[0xe2c2u+i-1u]==human)break;
        if(!i)return SCR_BAD_ARGUMENT;
        g[0xe2ce]=g[0x563c6u+i-1u];if(g[0xe2ce]==0u)g[0xe2cf]=10;
    }
    if(result){result->next_division=g[0xe2ce];result->super_league=g[0xe2d0]!=0;}
    return SCR_OK;
}
scr_status scr_league_load_player(uint8_t *g,size_t size) {
    unsigned i,slot,fuel,configuration;TRY(valid(g,size));
    if(g[0x50479]>=12u||g[0xe2d0]>11u)return SCR_BAD_ARGUMENT;
    configuration=g[0xe2d0];fuel=g[configuration?0xe32du:0xe32cu];
    if(!fuel||fuel>99u)return SCR_BAD_TRACK;
    memset(g+0xd3f8,0,0xd6d0u-0xd3f8u);memcpy(g+0xd3f8,g+0x1176cu+configuration,11);
    g[0xd520]=0;g[0xd521]=0x7f;g[0xd4dd]=0xba;
    for(i=0;i<3u;++i)g[0xe208u+i]=9;
    slot=(unsigned)g[0x50479]+12u;g[0xe208u+slot]=0;g[0xe220u+slot]=0;g[0xe238u+slot]=0;
    g[0xd542]=4;g[0xd543]=0;g[0xd499]=4;
    memcpy(g+0x53ea2,g+0x54fb8,5);g[0x53ea5]=0x3b;
    g[0xe320]=(uint8_t)((fuel/10u)*16u+fuel%10u);g[0xd495]=g[0xe320];g[0xd4b5]=g[0xe2cf];
    memset(g+0x3d6,0,128);
    return SCR_OK;
}
scr_status scr_league_new_career(uint8_t *g,size_t size) {
    unsigned i;uint8_t random;TRY(valid(g,size));
    g[0x50476]=0;g[0x50479]=11;g[0xe2ce]=0;g[0xe2cf]=10;g[0xe2d0]=0;
    memcpy(g+0x53ea2,g+0x54fb8,5);g[0x53ea5]=0x3b;
    for(i=12u;i>0;--i){g[0xe2c2u+i-1u]=(uint8_t)(i-1u);TRY(random_byte(g,&random));}
    TRY(scr_league_initialize_tables(g,size));return SCR_OK;
}
scr_status scr_league_begin_season(uint8_t *g,size_t size) {
    unsigned i;TRY(valid(g,size));if(g[0x50476])return SCR_BAD_ARGUMENT;
    TRY(scr_league_initialize_tables(g,size));
    g[0x50478]=6;g[0x5047b]=0;g[0xe335]=0;g[0xe322]=0x80;
    for(i=0;i<24u;++i){g[0xe208u+i]=i<16u?9u:0u;g[0xe220u+i]=0;g[0xe238u+i]=0;}
    g[0xe323]=0;g[0xe324]=0;g[0xd45b]&=0x7fu;return SCR_OK;
}
scr_status scr_league_next_pairing(uint8_t *g,size_t size,scr_league_pair *pair) {
    unsigned index;TRY(valid(g,size));if(!pair||g[0x50476]||g[0xe2ce]>=4u)return SCR_BAD_ARGUMENT;
    g[0xd45f]=g[0xe2ce];TRY(scr_league_configure_players(g,size));
    index=(unsigned)g[0xe2ce]*2u+(g[0xe335]&1u);g[0xe333]=g[0x561c2u+index];
    if(g[0xe333]>=SCR_TRACK_COUNT)return SCR_BAD_TRACK;
    memset(pair,0,sizeof(*pair));pair->player1=g[0xe327];pair->player2=g[0xe328];
    pair->human=g[0x50479];pair->division=g[0xe2ce];pair->race=g[0xe335];pair->track=g[0xe333];
    pair->human_race=pair->player1==pair->human||pair->player2==pair->human;
    if(pair->human_race){pair->opponent=pair->player1==pair->human?pair->player2:pair->player1;g[0xe329]=pair->opponent;}
    return SCR_OK;
}
scr_status scr_league_resolve_round(uint8_t *g,size_t size,uint8_t outcome) {
    TRY(valid(g,size));if(g[0x50476])return SCR_BAD_ARGUMENT;g[0xd4b4]=outcome;
    return scr_league_random_results(g,size);
}
scr_status scr_league_advance_round(uint8_t *g,size_t size,int *complete) {
    uint16_t total;TRY(valid(g,size));if(!complete||g[0x50476]||g[0x50478]!=6u)return SCR_BAD_ARGUMENT;
    ++g[0x5047b];++g[0xe335];total=(uint16_t)(((unsigned)g[0x49572]<<8)|g[0x49573]);++total;
    g[0x49572]=(uint8_t)(total>>8);g[0x49573]=(uint8_t)total;
    *complete=g[0xe335]>=g[0x50478];if(*complete)g[0xe335]=0;return SCR_OK;
}
scr_status scr_league_export_state(const uint8_t *g,size_t size,uint8_t *state,size_t capacity) {
    TRY(valid(g,size));if(!state)return SCR_BAD_ARGUMENT;if(capacity<SCR_LEAGUE_STATE_BYTES)return SCR_BAD_SIZE;
    memcpy(state,g+0xe2b6,SCR_LEAGUE_STATE_BYTES);return SCR_OK;
}
scr_status scr_league_import_state(uint8_t *g,size_t size,const uint8_t *state,size_t length) {
    unsigned i;unsigned mask=0;TRY(valid(g,size));if(!state)return SCR_BAD_ARGUMENT;
    if(length!=SCR_LEAGUE_STATE_BYTES)return SCR_BAD_SIZE;
    for(i=12u;i<24u;++i){if(state[i]>=12u)return SCR_BAD_ARGUMENT;mask|=1u<<state[i];}
    if(mask!=0xfffu||state[24]>=4u||state[25]>10u||(state[26]!=0u&&state[26]!=11u))return SCR_BAD_ARGUMENT;
    memmove(g+0xe2b6,state,SCR_LEAGUE_STATE_BYTES);return SCR_OK;
}
#undef TRY
