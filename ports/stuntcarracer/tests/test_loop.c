#include "scr_loop.h"
#include "scr_league.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"loop test %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void render_frequency(const uint8_t *assets,unsigned track,int ntsc,int racing) {
    scr_status status;
    uint8_t *game=malloc(SCR_DATA_SIZE);
    scr_practice_loop *reference,*extra;
    scr_audio *mixer=malloc(sizeof(*mixer));
    uint8_t *rgb_copy=malloc(SCR_RGB_SIZE);
    const uint8_t *rgb=NULL;
    unsigned tick,frame,steps,reference_steps,total_steps=0,first_movement=0;
    uint8_t opponent_segment=0;uint16_t opponent_progress=0;int opponent_moved=0;
    CHECK(game&&mixer&&rgb_copy);memcpy(game,assets,SCR_DATA_SIZE);
    if(racing){
        game[0x4953c]=0;CHECK(scr_league_new_career(game,SCR_DATA_SIZE)==SCR_OK);
        CHECK(scr_league_begin_season(game,SCR_DATA_SIZE)==SCR_OK);
        game[0xe329]=9;game[0xe2d0]=(uint8_t)(ntsc?11u:0u);
    }
    reference=scr_practice_create_game(game,assets,SCR_DATA_SIZE,track,ntsc,racing,&status);
    extra=scr_practice_create_game(game,assets,SCR_DATA_SIZE,track,ntsc,racing,&status);
    CHECK(reference&&extra);
    if(racing){
        const uint8_t *g=scr_practice_state(reference);
        opponent_segment=g[0xd41d];opponent_progress=(uint16_t)(((unsigned)g[0xd40c]<<8)|g[0xd40d]);
    }
    CHECK(scr_practice_render(extra,NULL)==SCR_BAD_ARGUMENT);
    scr_input_set_joystick(scr_practice_input(reference),SCR_INPUT_UP|SCR_INPUT_FIRE);
    scr_input_set_joystick(scr_practice_input(extra),SCR_INPUT_UP|SCR_INPUT_FIRE);
    for(tick=0;tick<(racing?2000u:16u);++tick) {
        const uint8_t *g;
        CHECK(scr_practice_advance(reference,1,&reference_steps)==SCR_OK);
        CHECK(scr_practice_advance(extra,1,&steps)==SCR_OK&&steps==reference_steps);
        CHECK(racing||steps==1u);total_steps+=steps;
        g=scr_practice_state(reference);
        if(g[0xd41d]!=opponent_segment || (((unsigned)g[0xd40c]<<8)|g[0xd40d])!=opponent_progress){
            if(!opponent_moved)first_movement=tick;
            opponent_moved=1;
        }
        if(tick<16u || !(tick&63u)){
            CHECK(!memcmp(scr_practice_state(extra),g,SCR_DATA_SIZE));
            CHECK(!memcmp(scr_practice_rgb(extra),scr_practice_rgb(reference),SCR_RGB_SIZE));
        }
        if(tick<16u)*mixer=*scr_practice_audio(extra);
        for(frame=0;frame<(tick<16u?4u:0u);++frame) {
            CHECK(scr_practice_render(extra,&rgb)==SCR_OK&&rgb);
            if(!frame)memcpy(rgb_copy,rgb,SCR_RGB_SIZE);
            else CHECK(!memcmp(rgb_copy,rgb,SCR_RGB_SIZE));
            CHECK(!memcmp(scr_practice_state(extra),scr_practice_state(reference),SCR_DATA_SIZE));
            CHECK(!memcmp(scr_practice_rgb(extra),scr_practice_rgb(reference),SCR_RGB_SIZE));
            CHECK(!memcmp(scr_practice_audio(extra),mixer,sizeof(*mixer)));
            CHECK(!memcmp(scr_practice_input(extra),scr_practice_input(reference),sizeof(scr_input)));
            CHECK(scr_practice_omitted_draw_commands(extra)==0);
        }
        if(racing&&opponent_moved&&tick>=first_movement+100u&&total_steps>=300u)break;
    }
    if(racing && (!opponent_moved || total_steps<300u)){
        const uint8_t *g=scr_practice_state(reference);
        fprintf(stderr,"opponent did not race: track%u ntsc%d steps%u timer%u start%u wheel%u ai%u speed%u,%u pos%u,%u\n",
            track,ntsc,total_steps,g[0xd4df],g[0xd4c4],g[0xd47e],g[0xd444],g[0xd4ee],g[0xd4ef],g[0xd40c],g[0xd40d]);
    }
    CHECK(!racing || (opponent_moved&&total_steps>=300u));
    CHECK(!memcmp(scr_practice_state(extra),scr_practice_state(reference),SCR_DATA_SIZE));
    CHECK(!memcmp(scr_practice_rgb(extra),scr_practice_rgb(reference),SCR_RGB_SIZE));
    if(racing)printf("PASS competitive countdown and AI movement: track%u %s, %u steps, extra rendering isolated\n",track,ntsc?"NTSC":"PAL",total_steps);
    CHECK(scr_input_rawkey(scr_practice_input(extra),0x19)==SCR_KEY_MATRIX_CHANGED);
    CHECK(scr_practice_advance(extra,1,&steps)==SCR_OK&&steps==0);
    CHECK(scr_practice_render(extra,&rgb)==SCR_OK&&rgb==scr_practice_rgb(extra));
    scr_practice_destroy(extra);scr_practice_destroy(reference);free(rgb_copy);free(mixer);free(game);
}
static void real_data(const char *path) {
    uint8_t *original=malloc(SCR_DATA_SIZE),*copy=malloc(SCR_DATA_SIZE);
    FILE *file=fopen(path,"rb");unsigned track,frame,steps;
    CHECK(original&&copy&&file);CHECK(fread(original,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);
    CHECK(fgetc(file)==EOF);CHECK(fclose(file)==0);memcpy(copy,original,SCR_DATA_SIZE);
    for(track=0;track<8;++track) {
        render_frequency(original,track,0,0);render_frequency(original,track,1,0);
        render_frequency(original,track,0,1);render_frequency(original,track,1,1);
        scr_status status;scr_practice_loop *loop=scr_practice_create(original,SCR_DATA_SIZE,track,0,&status);
        uint8_t before[12];
        CHECK(loop&&status==SCR_OK);CHECK(!memcmp(original,copy,SCR_DATA_SIZE));
        CHECK(scr_practice_hz(loop)==50u && scr_practice_missing_features(loop)!=0);
        CHECK(!(scr_practice_missing_features(loop)&(SCR_LOOP_MISSING_ORIGINAL_RENDER_QUEUE|
            SCR_LOOP_MISSING_RACE_TIMERS_HUD|SCR_LOOP_MISSING_DYNAMIC_BRIDGE|SCR_LOOP_MISSING_COLLISION_SPRITES)));
        memcpy(before,scr_practice_state(loop)+0xd5d8,12);
        CHECK(scr_input_rawkey(scr_practice_input(loop),0x19)==SCR_KEY_MATRIX_CHANGED);
        CHECK(scr_practice_advance(loop,1,&steps)==SCR_OK && steps==0);
        CHECK(scr_practice_is_paused(loop));
        CHECK(scr_practice_advance(loop,100,&steps)==SCR_OK && steps==0);
        CHECK(!memcmp(before,scr_practice_state(loop)+0xd5d8,12));
        CHECK(scr_input_rawkey(scr_practice_input(loop),0x99)==SCR_KEY_MATRIX_CHANGED);
        CHECK(scr_practice_advance(loop,1,&steps)==SCR_OK && steps==0);
        CHECK(scr_input_rawkey(scr_practice_input(loop),0x19)==SCR_KEY_MATRIX_CHANGED);
        CHECK(scr_practice_advance(loop,1,&steps)==SCR_OK && steps==1);
        CHECK(!scr_practice_is_paused(loop));
        CHECK(scr_input_rawkey(scr_practice_input(loop),0x99)==SCR_KEY_MATRIX_CHANGED);
        scr_input_set_joystick(scr_practice_input(loop),SCR_INPUT_UP|SCR_INPUT_FIRE);
        for(frame=0;frame<800;++frame) {
            status=scr_practice_advance(loop,1,&steps);
            if(status!=SCR_OK)fprintf(stderr,"track%u frame%u: status%d\n",track,frame,(int)status);
            CHECK(status==SCR_OK && steps==1);
        }
        CHECK(memcmp(before,scr_practice_state(loop)+0xd5d8,12)!=0);
        CHECK(memcmp(before,scr_practice_state(loop)+0xd5d8,4)!=0 ||
              memcmp(before+8,scr_practice_state(loop)+0xd5e0,4)!=0);
        CHECK(scr_practice_omitted_draw_commands(loop)==0);
        CHECK(scr_practice_rgb(loop));scr_practice_destroy(loop);
        printf("PASS native practice integration track%u: 800 input/physics/contact/render ticks; horizontal position changed\n",track);
    }
    CHECK(!memcmp(original,copy,SCR_DATA_SIZE));free(copy);free(original);
}
int main(int argc,char **argv) {
    unsigned frames;
    const uint8_t *rgb=(const uint8_t *)"unused";
    for(frames=0;frames<256;++frames) {
        unsigned expected=frames>=1u && frames<=129u?frames:1u;
        CHECK(scr_loop_source_step_count((uint8_t)frames)==expected);
    }
    CHECK(scr_practice_advance(NULL,1,NULL)==SCR_BAD_ARGUMENT);
    CHECK(scr_practice_render(NULL,&rgb)==SCR_BAD_ARGUMENT&&rgb==NULL);
    CHECK(scr_practice_render(NULL,NULL)==SCR_BAD_ARGUMENT);
    if(argc==2)real_data(argv[1]);else CHECK(argc==1);
    puts("Source byte-counter catch-up and practice integration checks passed");return 0;
}
