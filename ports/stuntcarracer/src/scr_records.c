#include "scr_records.h"
#include <string.h>
scr_status scr_records_init(scr_records *records,const uint8_t *game,size_t size) {
    unsigned i;
    if(!records || !game)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    for(i=0;i<256u;++i)records->lap[i]=records->race[i]=game[0x4e830u+(i&15u)];
    return SCR_OK;
}
scr_status scr_records_transfer(scr_records *records,uint8_t *game,size_t size,int load) {
    unsigned row,i;uint8_t *lap,*race;
    const size_t times[3]={0xe208,0xe220,0xe238};
    if(!records || !game)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(game[0xe333]>=8u)return SCR_BAD_TRACK;
    row=game[0x561c2u+game[0xe333]];
    if(row>=8u)return SCR_BAD_TRACK;
    if(game[0xe2d0])row+=8u;
    lap=records->lap+row*16u;race=records->race+row*16u;
    game[0xd41b]=(uint8_t)(load?0x80u:0u);
    if(load){
        memcpy(game+0x50548,lap,12);memcpy(game+0x50555,race,12);
        for(i=0;i<3u;++i){game[times[i]+14u]=lap[12u+i];game[times[i]+15u]=race[12u+i];}
    }else{
        memcpy(lap,game+0x50548,12);memcpy(race,game+0x50555,12);
        for(i=0;i<3u;++i){lap[12u+i]=game[times[i]+14u];race[12u+i]=game[times[i]+15u];}
    }
    return SCR_OK;
}
