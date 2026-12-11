#include "scr_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"save:%d %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void){
    uint8_t *game=calloc(SCR_DATA_SIZE,1),*other=calloc(SCR_DATA_SIZE,1),*before=malloc(SCR_DATA_SIZE);
    uint8_t bytes[SCR_SAVE_BYTES],checkpoint[27],loaded[27];scr_records records,copy,old;unsigned i;int active=-1,checkpoint_valid= -1;
    CHECK(game&&other&&before);
    for(i=0;i<12u;++i){game[0xe2c2u+i]=(uint8_t)i;game[0xe30eu+i]=(uint8_t)i;}
    game[0x50478]=6;game[0x50479]=11;game[0xe335]=3;game[0xe333]=7;
    game[0xe2ce]=2;game[0xe2cf]=8;game[0xe2d0]=11;
    memset(game+0x105aa,'A',192);game[0xe2de]=2;game[0xe22e]=0x59;
    memset(&records,0x5a,sizeof(records));memset(&copy,0,sizeof(copy));
    memcpy(checkpoint,game+0xe2b6,27);
    CHECK(scr_save_encode(game,SCR_DATA_SIZE,&records,1,checkpoint,1,bytes,sizeof(bytes))==SCR_OK);
    CHECK(!memcmp(bytes,"SCRPPC64",8)&&bytes[8]==1&&bytes[9]==1);
    CHECK(scr_save_decode(other,SCR_DATA_SIZE,&copy,&active,loaded,&checkpoint_valid,bytes,sizeof(bytes))==SCR_OK);
    CHECK(checkpoint_valid==1&&!memcmp(checkpoint,loaded,27));
    CHECK(active==1&&other[0xe335]==3&&other[0xe333]==7&&other[0xe22e]==0x59);
    CHECK(other[0xe2ce]==2&&other[0xe2d0]==11&&other[0xe2de]==2);
    CHECK(!memcmp(&records,&copy,sizeof(records))&&!memcmp(game+0x105aa,other+0x105aa,192));
    memcpy(before,other,SCR_DATA_SIZE);old=copy;
    for(i=0;i<sizeof(bytes);++i){
        bytes[i]^=1;active=-1;
        CHECK(scr_save_decode(other,SCR_DATA_SIZE,&copy,&active,loaded,&checkpoint_valid,bytes,sizeof(bytes))!=SCR_OK);
        CHECK(active== -1&&!memcmp(before,other,SCR_DATA_SIZE)&&!memcmp(&old,&copy,sizeof(copy)));
        bytes[i]^=1;
    }
    CHECK(scr_save_decode(other,SCR_DATA_SIZE,&copy,&active,loaded,&checkpoint_valid,bytes,sizeof(bytes)-1u)==SCR_BAD_SIZE);
    game[0xe2c2]=12;CHECK(scr_save_encode(game,SCR_DATA_SIZE,&records,1,checkpoint,1,bytes,sizeof(bytes))==SCR_BAD_ARGUMENT);
    free(before);free(other);free(game);puts("Native save round-trip and transactional corruption rejection passed");return 0;
}
