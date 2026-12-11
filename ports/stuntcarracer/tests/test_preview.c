#include "scr_preview.h"
#include "scr_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){fprintf(stderr,"preview test %d: %s\n",__LINE__,#v);exit(1);}}while(0)
static void real_data(const char *path){
    FILE *f=fopen(path,"rb");uint8_t *g=malloc(SCR_DATA_SIZE),*saved=malloc(SCR_DATA_SIZE),*first=malloc(SCR_PLANAR_SIZE);
    unsigned track,angle,fixture;scr_status status;scr_menu_action action;scr_menu *menu;
    CHECK(f&&g&&saved&&first);CHECK(fread(g,1,SCR_DATA_SIZE,f)==SCR_DATA_SIZE);CHECK(fgetc(f)==EOF);CHECK(fclose(f)==0);
    g[0x50479]=11;memcpy(saved,g,SCR_DATA_SIZE);
    for(fixture=0;fixture<16u;++fixture){
        track=fixture%8u;g[0xe2d0]=fixture<8u?0u:11u;memcpy(saved,g,SCR_DATA_SIZE);
        scr_preview *preview=scr_preview_create(g,SCR_DATA_SIZE,track,&status);
        CHECK(preview&&status==SCR_OK&&scr_preview_angle(preview)==0u);
        CHECK(!memcmp(g,saved,SCR_DATA_SIZE));CHECK(scr_preview_state(preview)!=g);
        memcpy(first,scr_preview_planar(preview),SCR_PLANAR_SIZE);
        for(angle=1;angle<=4u;++angle){
            CHECK(scr_preview_rotate(preview,1)==SCR_OK);CHECK(scr_preview_angle(preview)==(angle&3u));
            CHECK(!memcmp(g,saved,SCR_DATA_SIZE));
        }
        CHECK(!memcmp(first,scr_preview_planar(preview),SCR_PLANAR_SIZE));
        for(angle=0;angle<4u;++angle)CHECK(scr_preview_rotate(preview,-1)==SCR_OK);
        CHECK(scr_preview_angle(preview)==0u);CHECK(!memcmp(first,scr_preview_planar(preview),SCR_PLANAR_SIZE));
        CHECK(scr_preview_rotate(preview,0)==SCR_BAD_ARGUMENT);
        CHECK(scr_preview_rotate(preview,2)==SCR_BAD_ARGUMENT);
        scr_preview_destroy(preview);
    }
    g[0xe2d0]=0;
    menu=scr_menu_create(g,SCR_DATA_SIZE,SCR_MENU_MAIN,&status);CHECK(menu&&status==SCR_OK);
    memcpy(saved,g,SCR_DATA_SIZE);CHECK(scr_menu_show(menu,SCR_MENU_PREVIEW)==SCR_OK);CHECK(!memcmp(saved,g,SCR_DATA_SIZE));
    CHECK(scr_menu_rawkey(menu,0x4f,0,&action)==SCR_OK&&action.kind==SCR_MENU_ACTION_NONE);
    CHECK(!memcmp(saved,g,SCR_DATA_SIZE));CHECK(scr_menu_rawkey(menu,0xcf,0,&action)==SCR_OK);
    CHECK(scr_menu_rawkey(menu,0x40,0,&action)==SCR_OK&&action.kind==SCR_MENU_ACTION_CONTINUE);
    CHECK(!memcmp(saved,g,SCR_DATA_SIZE));CHECK(scr_menu_rawkey(menu,0xc0,0,&action)==SCR_OK);
    CHECK(scr_menu_rawkey(menu,0x45,0,&action)==SCR_OK&&action.kind==SCR_MENU_ACTION_CANCEL);
    CHECK(!memcmp(saved,g,SCR_DATA_SIZE));scr_menu_destroy(menu);
    free(first);free(saved);free(g);puts("PASS all eight normal/Super League previews, four views and round-trip rotations, private caller state and menu Continue/Cancel");
}
int main(int argc,char **argv){
    scr_status status;uint8_t *g=calloc(SCR_DATA_SIZE,1);
    CHECK(g);CHECK(!scr_preview_create(NULL,SCR_DATA_SIZE,0,&status)&&status==SCR_BAD_ARGUMENT);
    CHECK(!scr_preview_create(g,1,0,&status)&&status==SCR_BAD_SIZE);
    CHECK(!scr_preview_create(g,SCR_DATA_SIZE,8,&status)&&status==SCR_BAD_ARGUMENT);
    CHECK(scr_preview_rotate(NULL,1)==SCR_BAD_ARGUMENT);
    CHECK(scr_preview_frame(NULL,NULL,NULL,0,NULL,0)==SCR_BAD_ARGUMENT);
    CHECK(!scr_preview_rgb(NULL)&&!scr_preview_planar(NULL)&&!scr_preview_state(NULL)&&!scr_preview_visibility(NULL));
    free(g);if(argc==2)real_data(argv[1]);else CHECK(argc==1);
    puts("Preview bounds checks passed");return 0;
}
