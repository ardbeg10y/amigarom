#include "scr_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){fprintf(stderr,"menu test %d: %s\n",__LINE__,#v);exit(1);}}while(0)
static scr_menu_action press(scr_menu *m,uint8_t raw,uint8_t ascii){
    scr_menu_action a,ignored;
    CHECK(scr_menu_rawkey(m,raw,ascii,&a)==SCR_OK);
    CHECK(scr_menu_rawkey(m,(uint8_t)(raw|0x80u),0,&ignored)==SCR_OK);
    return a;
}
static void real_data(const char *path,const char *output){
    uint8_t *g=malloc(SCR_DATA_SIZE),*original=malloc(SCR_DATA_SIZE);
    uint8_t records[256],before[SCR_PLANAR_SIZE];FILE *file=fopen(path,"rb");
    scr_menu *m;scr_menu_action a;scr_status status;unsigned p,i;
    CHECK(g&&original&&file);CHECK(fread(g,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);CHECK(fgetc(file)==EOF);CHECK(fclose(file)==0);
    memcpy(original,g,SCR_DATA_SIZE);g[0xe2ce]=0;g[0x50479]=11;g[0xe329]=1;g[0x50478]=6;
    for(i=0;i<12u;++i){g[0xe30eu+i]=(uint8_t)i;g[0xe2c2u+i]=(uint8_t)i;}
    memcpy(g+0x105abu+11u*16u,"Player      ",12);
    m=scr_menu_create(g,SCR_DATA_SIZE,SCR_MENU_GAME_MODE,&status);CHECK(m&&status==SCR_OK);
    CHECK(scr_menu_show(m,(scr_menu_page)-1)==SCR_BAD_ARGUMENT);
    for(p=0;p<=SCR_MENU_PROMOTION;++p){
        CHECK(scr_menu_show(m,(scr_menu_page)p)==SCR_OK);CHECK(scr_menu_rgb(m)&&scr_menu_planar(m));
        if(output){char name[1024];int n=snprintf(name,sizeof(name),"%s/menu-%u.ppm",output,p);
            CHECK(n>0&&(size_t)n<sizeof(name));file=fopen(name,"wb");CHECK(file);
            CHECK(fprintf(file,"P6\n320 200\n255\n")>0);CHECK(fwrite(scr_menu_rgb(m),1,SCR_RGB_SIZE,file)==SCR_RGB_SIZE);CHECK(fclose(file)==0);
        }
    }
    for(i=0;i<4u;++i){g[0xe2ce]=(uint8_t)i;CHECK(scr_menu_show(m,SCR_MENU_STANDINGS)==SCR_OK);}
    g[0xe2ce]=0;
    /* Points must remain beneath the PTS heading on the grey panel, not over
     * the wooden border. Compare the actual changed pixels for0 ->12. */
    {
        unsigned driver=g[0xe30eu+g[0x4c442]],x,y,changed=0;
        uint8_t *rgb_before=malloc(SCR_RGB_SIZE);CHECK(rgb_before);
        g[0xe302u+driver]=0;CHECK(scr_menu_show(m,SCR_MENU_STANDINGS)==SCR_OK);memcpy(rgb_before,scr_menu_rgb(m),SCR_RGB_SIZE);
        g[0xe302u+driver]=12;CHECK(scr_menu_show(m,SCR_MENU_STANDINGS)==SCR_OK);
        for(y=0;y<SCR_HEIGHT;++y)for(x=0;x<SCR_WIDTH;++x){size_t off=(y*SCR_WIDTH+x)*3u;
            if(memcmp(rgb_before+off,scr_menu_rgb(m)+off,3)){CHECK(x>=231u&&x<245u&&y>=120u&&y<128u);++changed;}
        }
        CHECK(changed);free(rgb_before);
    }
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);
    CHECK(g[0xd4d6]==1u);a=press(m,0x40,0);CHECK(a.kind==SCR_MENU_ACTION_NONE&&scr_menu_current_page(m)==SCR_MENU_DIVISION);
    a=press(m,0x02,0);CHECK(a.kind==SCR_MENU_ACTION_NONE&&g[0xd4d6]==1u);
    a=press(m,0x44,0);CHECK(a.kind==SCR_MENU_ACTION_NONE&&scr_menu_current_page(m)==SCR_MENU_TRACK&&g[0x5047c]==2u);
    a=press(m,0x02,0);CHECK(g[0xd4d6]==1u);a=press(m,0x40,0);
    CHECK(a.kind==SCR_MENU_ACTION_PRACTICE&&a.division==2u&&a.track_index==original[0x561c2+5u]);
    CHECK(g[0xe322]==1u&&g[0x5047d]==1u);
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);a=press(m,0x03,0);CHECK(g[0xd4d6]==2u);
    a=press(m,0x44,0);CHECK(a.kind==SCR_MENU_ACTION_START_SEASON);
    CHECK(scr_menu_show(m,SCR_MENU_STORAGE)==SCR_OK);a=press(m,0x01,0);a=press(m,0x44,0);CHECK(a.kind==SCR_MENU_ACTION_LOAD);
    CHECK(scr_menu_show(m,SCR_MENU_STORAGE)==SCR_OK);a=press(m,0x02,0);a=press(m,0x44,0);CHECK(a.kind==SCR_MENU_ACTION_SAVE);
    CHECK(scr_menu_show(m,SCR_MENU_GAME_MODE)==SCR_OK);a=press(m,0x44,0);CHECK(scr_menu_current_page(m)==SCR_MENU_NAME);
    a=press(m,0x20,'J');a=press(m,0x31,'o');a=press(m,0x33,'e');a=press(m,0x44,0);
    CHECK(a.kind==SCR_MENU_ACTION_SINGLE_PLAYER&&!memcmp(g+0x105abu+11u*16u,"Joe         ",12));
    g[0xe322]=0;
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);g[0xd4d6]=0;
    a=press(m,0x4c,0);CHECK(g[0xd4d6]==0u);
    for(i=0;i<8u;++i)a=press(m,0x4d,0);
    CHECK(g[0xd4d6]==3u);
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);
    CHECK(scr_menu_rawkey(m,0x4d,0,&a)==SCR_OK);CHECK(g[0xd4d6]==2u);
    CHECK(scr_menu_rawkey(m,0x4d,0,&a)==SCR_OK);CHECK(g[0xd4d6]==2u);
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);a=press(m,0x4d,0);CHECK(g[0xd4d6]==2u);
    CHECK(scr_menu_show(m,SCR_MENU_MATCHUP)==SCR_OK);a=press(m,0x45,0);CHECK(a.kind==SCR_MENU_ACTION_CONTINUE);
    CHECK(scr_menu_show(m,SCR_MENU_RESULTS)==SCR_OK);a=press(m,0x44,0);CHECK(a.kind==SCR_MENU_ACTION_CONTINUE);
    CHECK(scr_menu_show(m,SCR_MENU_STANDINGS)==SCR_OK);a=press(m,0x40,0);CHECK(a.kind==SCR_MENU_ACTION_CONTINUE);
    for(i=0;i<16u;++i)memcpy(records+i*16u,g+0x4e830,16);
    CHECK(scr_menu_show(m,SCR_MENU_RECORDS)==SCR_OK);memcpy(before,scr_menu_planar(m),SCR_PLANAR_SIZE);
    memcpy(records,"Joe         ",12);records[12]=1;records[13]=0x23;records[14]=0x45;
    CHECK(scr_menu_set_records(m,records,256,records,256)==SCR_OK);CHECK(memcmp(before,scr_menu_planar(m),SCR_PLANAR_SIZE));
    CHECK(scr_menu_set_records(m,records,128,records,256)==SCR_BAD_SIZE);
    CHECK(scr_menu_show(m,SCR_MENU_MAIN)==SCR_OK);memcpy(before,scr_menu_planar(m),SCR_PLANAR_SIZE);
    CHECK(scr_menu_set_notice(m,"Game saved") == SCR_OK);CHECK(memcmp(before,scr_menu_planar(m),SCR_PLANAR_SIZE));
    CHECK(scr_menu_set_notice(m,NULL)==SCR_OK);CHECK(!memcmp(before,scr_menu_planar(m),SCR_PLANAR_SIZE));
    scr_menu_destroy(m);free(original);free(g);
    puts("PASS original local menu routes, all eleven pages, records and input edge/return behavior");
}
int main(int argc,char **argv){
    uint8_t *g=calloc(SCR_DATA_SIZE,1),*frame=calloc(SCR_PLANAR_SIZE,1);scr_status status;unsigned i;
    CHECK(g&&frame);CHECK(scr_menu_move(NULL,0,1)==SCR_BAD_ARGUMENT);CHECK(scr_menu_move(g,0,1)==SCR_BAD_SIZE);
    CHECK(scr_menu_set_track(g,SCR_DATA_SIZE,8)==SCR_BAD_ARGUMENT);CHECK(scr_menu_frame(g,0,frame,SCR_PLANAR_SIZE)==SCR_BAD_SIZE);
    CHECK(scr_menu_cursor(g,SCR_DATA_SIZE,frame,SCR_PLANAR_SIZE,0)==SCR_BAD_ARGUMENT);
    CHECK(!scr_menu_create(NULL,SCR_DATA_SIZE,SCR_MENU_MAIN,&status)&&status==SCR_BAD_ARGUMENT);
    for(i=0;i<8u;++i)g[0x561c2u+i]=(uint8_t)i;
    CHECK(scr_menu_set_track(g,SCR_DATA_SIZE,7)==SCR_OK&&g[0xe333]==7u);
    free(frame);free(g);
    if(argc==2||argc==3)real_data(argv[1],argc==3?argv[2]:NULL);else CHECK(argc==1);
    puts("Menu bounds and data contract checks passed");return 0;
}
