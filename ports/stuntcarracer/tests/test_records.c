#include "scr_records.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"records:%d %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void){
    uint8_t *game=calloc(SCR_DATA_SIZE,1);scr_records records;unsigned track,context,i;
    CHECK(game);for(i=0;i<16u;++i)game[0x4e830u+i]=(uint8_t)i;
    CHECK(scr_records_init(&records,game,SCR_DATA_SIZE)==SCR_OK);
    for(i=0;i<256u;++i)CHECK(records.lap[i]==(i&15u)&&records.race[i]==(i&15u));
    for(track=0;track<8u;++track)game[0x561c2u+track]=(uint8_t)(7u-track);
    for(context=0;context<2u;++context)for(track=0;track<8u;++track){
        unsigned row=(7u-track+8u*context)*16u;
        game[0xe333]=(uint8_t)track;game[0xe2d0]=(uint8_t)(context?11u:0u);
        memset(game+0x50548,(int)(track+32u),12);memset(game+0x50555,(int)(context+65u),12);
        game[0xe216]=1;game[0xe22e]=0x23;game[0xe246]=0x45;
        game[0xe217]=4;game[0xe22f]=0x56;game[0xe247]=0x78;
        CHECK(scr_records_transfer(&records,game,SCR_DATA_SIZE,0)==SCR_OK);
        CHECK(records.lap[row]==track+32u&&records.race[row]==context+65u);
        CHECK(records.lap[row+12u]==1&&records.race[row+14u]==0x78);
        memset(game+0x50548,0,12);memset(game+0x50555,0,12);game[0xe216]=0;
        CHECK(scr_records_transfer(&records,game,SCR_DATA_SIZE,1)==SCR_OK);
        CHECK(game[0xe216]==1&&game[0xe246]==0x45&&game[0x50548]==track+32u);
    }
    game[0xe333]=8;CHECK(scr_records_transfer(&records,game,SCR_DATA_SIZE,1)==SCR_BAD_TRACK);
    CHECK(scr_records_init(NULL,game,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);
    free(game);puts("Original record table mapping and round trips passed");return 0;
}
