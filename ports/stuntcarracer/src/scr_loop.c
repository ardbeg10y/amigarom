#include "scr_loop.h"
#include "scr_controls.h"
#include "scr_simulation.h"
#include "scr_render.h"
#include "scr_bridge.h"
#include "scr_hud.h"
#include "scr_race.h"
#include "scr_overlay.h"
#include "scr_damage.h"
#include "scr_mountains.h"
#include "scr_sourceframe.h"
#include "scr_farview.h"
#include "scr_opponent.h"
#include "scr_league.h"
#include <stdlib.h>
#include <string.h>

struct scr_practice_loop {
    struct scr_practice_loop *presentation;
    uint8_t *game,*planar,*scene_planar,*rgb;
    scr_simulation simulation;
    scr_input input;
    scr_audio audio;
    scr_visibility visibility;
    scr_race race;
    scr_overlay overlay;
    uint8_t wheel_sprites[2];
    unsigned hz;
    uint32_t infinite_boost;
    uint64_t omitted_draw_commands;
    int paused,pause_key_held;
    scr_flow_action action;
    int frame_initialized;
};
static uint16_t r16(const uint8_t *g,size_t p) {return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static void w16(uint8_t *g,size_t p,uint16_t v) {g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static void reset_debris(uint8_t *g) {
    unsigned i;
    for(i=0;i<32u;++i)w16(g,0xdcc0u+i*2u,0xd4);
}

unsigned scr_loop_source_step_count(uint8_t frames) {
    uint8_t counter=(uint8_t)(frames-1u);
    unsigned result=0;
    do {++result;counter=(uint8_t)(counter-1u);}while(!(counter&0x80u));
    return result;
}
static scr_status play_effect(scr_practice_loop *loop,unsigned sample) {
    loop->audio.sample[1].period=r16(loop->game,0xcfe2);
    loop->audio.sample[3].volume=loop->game[0xd005];
    loop->audio.sample[4].volume=loop->game[0xd015];
    return scr_audio_play(&loop->audio,sample);
}
static scr_status sounds(scr_practice_loop *loop,const scr_dynamics_events *events) {
    unsigned i;
    for(i=0;i<events->count;++i) {
        scr_status status=play_effect(loop,events->sample[i]);
        if(status!=SCR_OK)return status;
    }
    return SCR_OK;
}
static scr_status update_engine(scr_practice_loop *loop) {
    uint8_t *g=loop->game;
    scr_engine_pitch pitch={r16(g,0xd534),r16(g,0xd4f4),g[0x4cf46],g[0xd463]};
    uint16_t ignored;
    scr_status status=scr_audio_update_engine_delta(&pitch,g[0xd47e],g[0xd447],r16(g,0xd630));
    if(status!=SCR_OK)return status;
    w16(g,0xd4f4,pitch.delta);g[0x4cf46]=pitch.noise;
    return scr_physics_random(&loop->simulation.physics,&ignored);
}
static scr_status vblank(scr_practice_loop *loop) {
    uint8_t *g=loop->game;
    scr_engine_pitch pitch={r16(g,0xd534),r16(g,0xd4f4),g[0x4cf46],g[0xd463]};
    scr_engine_command command;
    scr_status status;
    if(g[0x52fdb])--g[0x52fdb];
    ++g[0xd117];
    if(g[0x52fd8])--g[0x52fd8];
    if(g[0x52fda])--g[0x52fda];
    if((g[0x4f024]&0x80u) && !g[0xd4b9]) {
        status=scr_overlay_update_wheels(g,SCR_DATA_SIZE,loop->wheel_sprites);if(status!=SCR_OK)return status;
    }
    status=scr_audio_engine_tick(&pitch,&command);if(status!=SCR_OK)return status;
    w16(g,0xd534,pitch.accumulator);
    return scr_audio_select_engine(&loop->audio,&command);
}
static scr_status render(scr_practice_loop *loop) {
    size_t consumed,pixels;unsigned plane,row;
    scr_status status=scr_decode_image(loop->game+0x11aa4,0x15532u-0x11aa4u,
        loop->scene_planar,SCR_PLANAR_SIZE,&consumed);
    if(status!=SCR_OK)return status;
    status=scr_visibility_clear(&loop->visibility);if(status!=SCR_OK)return status;
    status=scr_sourceframe_render(&loop->visibility,&loop->simulation.track,
        loop->scene_planar,SCR_PLANAR_SIZE,&pixels);
    if(status!=SCR_OK)return status;
    if(!loop->frame_initialized) {
        memcpy(loop->planar,loop->scene_planar,SCR_PLANAR_SIZE);loop->frame_initialized=1;
    } else for(plane=0;plane<4u;++plane) {
        for(row=16;row<144u;++row) {
            size_t offset=plane*SCR_PLANE_SIZE+row*40u+4u;
            memcpy(loop->planar+offset,loop->scene_planar+offset,32);
        }
        for(row=144;row<160u;++row) {
            size_t offset=plane*SCR_PLANE_SIZE+row*40u+4u;
            memcpy(loop->planar+offset,loop->scene_planar+offset,4);
            memcpy(loop->planar+offset+28u,loop->scene_planar+offset+28u,4);
        }
    }
    return SCR_OK;
}
static scr_status race_commands(scr_practice_loop *loop,const scr_race_events *events) {
    unsigned i;uint8_t *g=loop->game;
    uint8_t horizontal=g[0xd46d],vertical=g[0xd46e];
    scr_status status=SCR_OK;
    for(i=0;i<events->count;++i) {
        const scr_race_event *event=&events->event[i];
        if(event->kind==SCR_RACE_CHARACTER || event->kind==SCR_RACE_DIGIT) {
            g[0xd46d]=event->horizontal_offset;g[0xd46e]=event->y_offset;
            g[0xd4d3]=event->transparency;
            if(event->kind==SCR_RACE_DIGIT)++g[0xd46d];
            status=scr_hud_character(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,
                event->kind==SCR_RACE_DIGIT?(uint8_t)(event->d0+0x30u):event->d0);
        } else if(event->kind==SCR_RACE_LAP_TIME) {
            status=scr_hud_lap_time(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,event->d0,event->d1,event->d2);
        } else if(event->kind==SCR_RACE_SAMPLE)status=play_effect(loop,event->d0);
        else if(event->kind==SCR_RACE_MESSAGE) { /* State already set; source draws on its next frame tail. */ }
        else if(event->kind==SCR_RACE_CAR_ICON) {
            size_t parameters=0x5ba6cu+(unsigned)event->d0*16u;
            status=scr_overlay_draw_masked(&loop->overlay,g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,
                event->d0,r16(g,parameters+8u),r16(g,parameters+10u));
        }
        else if(event->kind==SCR_RACE_EXISTING_HOLE || event->kind==SCR_RACE_NEW_HOLE) {
            status=scr_damage_hole(&loop->overlay,g,SCR_DATA_SIZE,loop->planar,NULL,SCR_PLANAR_SIZE,
                event->kind==SCR_RACE_EXISTING_HOLE?SCR_DAMAGE_EXISTING_HOLE:SCR_DAMAGE_NEW_HOLE,event->d2);
        }
        else ++loop->omitted_draw_commands;
        if(status!=SCR_OK)break;
    }
    g[0xd46d]=horizontal;g[0xd46e]=vertical;return status;
}
static scr_status damage_feedback(void *context) {
    scr_practice_loop *loop=context;
    scr_damage_report report;
    return scr_damage_update(&loop->simulation.physics,loop->planar,NULL,SCR_PLANAR_SIZE,&report);
}
static scr_status contact_commands(scr_practice_loop *loop,const scr_contact_events *events) {
    unsigned i;
    for(i=0;i<events->count;++i) {
        const scr_contact_event *command=&events->command[i];
        if(command->kind==SCR_CONTACT_EVENT_SAMPLE) {
            scr_status status=play_effect(loop,command->value);if(status!=SCR_OK)return status;
        } else if(command->kind==SCR_CONTACT_EVENT_SPARK || command->kind==SCR_CONTACT_EVENT_GRAPHIC ||
                  command->kind==SCR_CONTACT_EVENT_MASKED_OBJECT) {
            scr_status status=scr_overlay_draw_event(&loop->overlay,loop->game,SCR_DATA_SIZE,
                loop->planar,SCR_PLANAR_SIZE,command);
            if(status!=SCR_OK)return status;
        } else return SCR_BAD_ARGUMENT;
    }
    return SCR_OK;
}
static scr_status frame_tail(scr_practice_loop *loop) {
    scr_contact_events events;
    scr_status status;
    if(!loop->game[0xd4df] && (loop->game[0xd49c]&0x80u)) {
        status=scr_contact_collision_run(&loop->simulation.physics,SCR_CONTACT_COLLISION_GROUND,&events);
        if(status!=SCR_OK)return status;
        status=contact_commands(loop,&events);if(status!=SCR_OK)return status;
    }
    status=scr_contact_collision_run(&loop->simulation.physics,SCR_CONTACT_COLLISION_EDGE,&events);
    if(status!=SCR_OK)return status;
    status=contact_commands(loop,&events);if(status!=SCR_OK)return status;
    status=scr_contact_chain(&loop->simulation.physics,&events);if(status!=SCR_OK)return status;
    status=contact_commands(loop,&events);if(status!=SCR_OK)return status;
    status=scr_contact_run(&loop->simulation.physics,SCR_CONTACT_SUSPENSION_GRAPHICS);if(status!=SCR_OK)return status;
    status=scr_overlay_draw_gameplay_cockpit(&loop->overlay,loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE);
    if(status!=SCR_OK)return status;
    status=scr_hud_message(loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE);if(status!=SCR_OK)return status;
    return scr_planar_rgb(loop->planar,SCR_PLANAR_SIZE,loop->game+0x11a84,32,loop->rgb,SCR_RGB_SIZE);
}

typedef struct {scr_practice_loop *loop;int advance;} opponent_frame;
static scr_status opponent_prepare(void *context,int off_grid) {
    opponent_frame *frame=context;scr_practice_loop *loop=frame->loop;
    scr_status status;
    if(frame->advance){
        status=scr_opponent_run(&loop->simulation.physics,&loop->simulation.track,SCR_OPPONENT_LOGIC);
        if(status!=SCR_OK)return status;
        if(!off_grid){
            status=scr_opponent_run(&loop->simulation.physics,&loop->simulation.track,SCR_OPPONENT_DISTANCE);
            if(status!=SCR_OK)return status;
            status=scr_opponent_run(&loop->simulation.physics,&loop->simulation.track,SCR_OPPONENT_POSITIONING);
            if(status!=SCR_OK)return status;
        }
    }
    return scr_opponent_setup(&loop->simulation.track,&loop->visibility);
}
static scr_status prepare_frame(scr_practice_loop *loop,int advance_opponent) {
    opponent_frame frame={loop,advance_opponent};
    return scr_simulation_prepare_local_frame(&loop->simulation,opponent_prepare,&frame);
}

scr_practice_loop *scr_practice_create_game(const uint8_t *game,const uint8_t *assets,size_t size,unsigned track_index,int ntsc,int racing,scr_status *out) {
    scr_practice_loop *loop=NULL;
    scr_status status=SCR_BAD_ARGUMENT;
    scr_dynamics_events events;
    unsigned fuel;
    if(out)*out=status;
    if(!game || !assets || size!=SCR_DATA_SIZE || track_index>=SCR_TRACK_COUNT)return NULL;
    if(racing && (game[0x50479]>=12u || game[0xe329]>=12u ||
       game[0x50479]==game[0xe329] || (game[0xe2d0]!=0u && game[0xe2d0]!=11u)))return NULL;
    loop=calloc(1,sizeof(*loop));if(!loop)goto memory;
    loop->game=malloc(SCR_DATA_SIZE);loop->planar=malloc(SCR_PLANAR_SIZE);loop->rgb=malloc(SCR_RGB_SIZE);
    loop->scene_planar=malloc(SCR_PLANAR_SIZE);
    if(!loop->game || !loop->planar || !loop->rgb || !loop->scene_planar)goto memory;
    memcpy(loop->game,game,SCR_DATA_SIZE);
    memset(loop->game+0xd3f8,0,(racing?0xd6d0u:0xe338u)-0xd3f8u);
    /* Source first player-context row (normal car), outside original assetdata
     * and native initialization policy scoped to practice mode. */
    memcpy(loop->game+0xd3f8,game+0x1176c+(racing?game[0xe2d0]:0u),11);
    loop->game[0xe333]=(uint8_t)track_index;loop->game[0x4953c]=0;
    loop->game[0xe322]=(uint8_t)(racing?0x80u:0u);loop->game[0x50476]=0;
    if(!racing){loop->game[0x50479]=0;loop->game[0xe2cf]=10;memset(loop->game+0xe336,10,12);}
    loop->game[0xd499]=4;
    loop->game[0xe208]=9;loop->game[0xe209]=9;loop->game[0xe20a]=9;
    memcpy(loop->game+0x53ea2,loop->game+0x54fb8,5);loop->game[0x53ea5]=0x3b;
    loop->game[0x4ab4a]=0;loop->game[0xd4bc]=0x80;
    loop->game[0x5aab3]=(uint8_t)(racing&&game[0xe2d0]?0u:9u);
    loop->game[0x5aab2]=(uint8_t)(racing&&game[0xe2d0]?8u:10u);
    scr_hud_colors(loop->game,0,14);
    loop->hz=ntsc?60u:50u;scr_input_reset(&loop->input);
#define TRY(call) do{status=(call);if(status!=SCR_OK)goto fail;}while(0)
    TRY(scr_simulation_init(&loop->simulation,loop->game,SCR_DATA_SIZE,ntsc));
    TRY(scr_race_init(&loop->race,loop->game,SCR_DATA_SIZE,ntsc));
    TRY(scr_overlay_init(&loop->overlay,assets,size));
    TRY(scr_mountains_load(loop->game,SCR_DATA_SIZE));
    loop->wheel_sprites[0]=37;loop->wheel_sprites[1]=42;
    TRY(scr_track_expand(&loop->simulation.track,track_index));
    if(racing){
        /* Fuel metadata must come from the chosen expanded track. The exact
         * narrow source reset preserves career tables and driver records.
         */
        TRY(scr_league_load_player(loop->game,SCR_DATA_SIZE));
        loop->game[0xd4bc]=0x80;
    }
    loop->game[0xd41d]=loop->game[0xe31b];
    TRY(scr_track_build_grid(&loop->simulation.track));
    {
        unsigned index;
        for(index=0;index<=0x3eu;index+=2u){
            loop->game[0xd6d0u+index]=0x80;w16(loop->game,0xd770u+0x78u+index,0x8000);
        }
    }
    /* Source preview generates the animated profile before the render mesh. */
    TRY(scr_bridge_update(&loop->simulation.track,loop->simulation.physics.frame_multiplier,NULL,0,NULL));
    TRY(scr_visibility_init(&loop->visibility,loop->game,SCR_DATA_SIZE));
    {
        /* Geometry is originally generated in preview, before main-game
         * configuration is reloaded. Preserve configured player state here. */
        uint8_t configuration[0xd6d0u-0xd3f8u];
        memcpy(configuration,loop->game+0xd3f8,sizeof(configuration));
        TRY(scr_farview_generate(&loop->visibility,&loop->simulation.track));
        memcpy(loop->game+0xd3f8,configuration,sizeof(configuration));
        loop->game[0xd471]=0;
    }
    TRY(scr_audio_init(&loop->audio,assets,size,ntsc?3579545u:3546895u,48000u));
    loop->game[0xd4dd]=0xba;w16(loop->game,0xd520,0x7f);
    fuel=loop->game[(racing&&game[0xe2d0])?0xe32du:0xe32cu];
    if(!fuel || fuel>99u){status=SCR_BAD_TRACK;goto fail;}
    loop->game[0xe320]=(uint8_t)((fuel/10u)*16u+fuel%10u);
    loop->game[0xd495]=loop->game[0xe320];
    if(racing){
        loop->game[0xd41d]=loop->game[0xe31b];w16(loop->game,0xd40c,0x400);
        loop->game[0xd4ed]=0x4c;
        TRY(scr_opponent_initialize(&loop->simulation.physics,&loop->simulation.track,&loop->visibility));
    }
    TRY(scr_simulation_spawn(&loop->simulation,loop->game[0xe31b],&events));
    reset_debris(loop->game);
    TRY(sounds(loop,&events));
    TRY(scr_contact_run(&loop->simulation.physics,SCR_CONTACT_SUSPENSION_GRAPHICS));
    TRY(prepare_frame(loop,racing));
    loop->game[0xd472]=0x80;loop->game[0x4f024]=0x80;
    TRY(scr_audio_play(&loop->audio,7));TRY(update_engine(loop));TRY(render(loop));
    TRY(scr_overlay_draw_gameplay_cockpit(&loop->overlay,loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE));
    TRY(scr_hud_labels(loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE));
    TRY(scr_damage_all_holes(&loop->overlay,loop->game,SCR_DATA_SIZE,loop->planar,NULL,SCR_PLANAR_SIZE));
    TRY(scr_hud_fuel(loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE));
    {
        unsigned object;
        for(object=16;object<=18u;object+=2u) {
            size_t parameters=0x5ba6cu+object*16u;
            TRY(scr_overlay_draw_masked(&loop->overlay,loop->game,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,
                object,r16(loop->game,parameters+8u),r16(loop->game,parameters+10u)));
        }
    }
    TRY(scr_planar_rgb(loop->planar,SCR_PLANAR_SIZE,loop->game+0x11a84,32,loop->rgb,SCR_RGB_SIZE));
    TRY(scr_overlay_draw_wheel_sprites_rgb(&loop->overlay,loop->game,SCR_DATA_SIZE,loop->rgb,SCR_RGB_SIZE,loop->wheel_sprites));
    if(out)*out=SCR_OK;
    return loop;
memory:
    status=SCR_NO_MEMORY;
fail:
    scr_practice_destroy(loop);if(out)*out=status;return NULL;
#undef TRY
}

scr_practice_loop *scr_practice_create(const uint8_t *game,size_t size,unsigned track,int ntsc,scr_status *status) {
    return scr_practice_create_game(game,game,size,track,ntsc,0,status);
}
scr_practice_loop *scr_practice_create_race(const uint8_t *game,size_t size,unsigned track,int ntsc,scr_status *status) {
    return scr_practice_create_game(game,game,size,track,ntsc,1,status);
}

void scr_practice_destroy(scr_practice_loop *loop) {
    if(!loop)return;
    scr_practice_destroy(loop->presentation);
    free(loop->rgb);free(loop->scene_planar);free(loop->planar);free(loop->game);free(loop);
}
scr_input *scr_practice_input(scr_practice_loop *loop) {return loop?&loop->input:NULL;}
void scr_practice_trainer_action(scr_practice_loop *loop,scr_key_action action) {
    scr_input_trainer trainer;
    if(!loop)return;
    trainer.fuel=loop->game[0xe320];trainer.max_fuel=loop->game[0xd495];
    trainer.player1_lap_counter=loop->game[0xd420];trainer.infinite_boost=loop->infinite_boost;
    scr_input_apply_trainer(action,&trainer);
    loop->game[0xe320]=trainer.fuel;loop->game[0xd420]=trainer.player1_lap_counter;
    loop->infinite_boost=trainer.infinite_boost;
}
scr_audio *scr_practice_audio(scr_practice_loop *loop) {return loop?&loop->audio:NULL;}
const uint8_t *scr_practice_state(const scr_practice_loop *loop) {return loop?loop->game:NULL;}
const uint8_t *scr_practice_rgb(const scr_practice_loop *loop) {return loop?loop->rgb:NULL;}
scr_status scr_practice_render(scr_practice_loop *loop,const uint8_t **rgb) {
    scr_practice_loop *view;
    uint8_t *game,*planar,*scene,*output;
    scr_status status;
    if(rgb)*rgb=NULL;
    if(!loop || !rgb)return SCR_BAD_ARGUMENT;
    if(loop->paused || loop->action==SCR_FLOW_GAME_OVER || loop->action==SCR_FLOW_RETURN_TO_MENU) {
        *rgb=loop->rgb;return SCR_OK;
    }
    if(!loop->presentation) {
        view=calloc(1,sizeof(*view));if(!view)return SCR_NO_MEMORY;
        view->game=malloc(SCR_DATA_SIZE);view->planar=malloc(SCR_PLANAR_SIZE);
        view->scene_planar=malloc(SCR_PLANAR_SIZE);view->rgb=malloc(SCR_RGB_SIZE);
        if(!view->game || !view->planar || !view->scene_planar || !view->rgb) {
            scr_practice_destroy(view);return SCR_NO_MEMORY;
        }
        loop->presentation=view;
    }
    view=loop->presentation;
    game=view->game;planar=view->planar;scene=view->scene_planar;output=view->rgb;
    /* Refresh every mutable context, retaining only the view's allocations.
     * Original rendering changes game scratch, collision/RNG and flame state;
     * none of these changes may reach the authoritative simulation or mixer.
     * Audio sample pointers remain read-only; this view never mixes/pumps IO.
     */
    *view=*loop;view->presentation=NULL;
    view->game=game;view->planar=planar;view->scene_planar=scene;view->rgb=output;
    memcpy(game,loop->game,SCR_DATA_SIZE);memcpy(planar,loop->planar,SCR_PLANAR_SIZE);
    view->simulation.physics.data=game;view->simulation.track.data=game;
    view->visibility.data=game;view->race.data=game;
    status=prepare_frame(view,0);if(status!=SCR_OK)return status;
    status=render(view);if(status!=SCR_OK)return status;
    status=frame_tail(view);if(status!=SCR_OK)return status;
    status=scr_overlay_draw_wheel_sprites_rgb(&view->overlay,game,SCR_DATA_SIZE,
        output,SCR_RGB_SIZE,view->wheel_sprites);
    if(status!=SCR_OK)return status;
    *rgb=output;return SCR_OK;
}
unsigned scr_practice_hz(const scr_practice_loop *loop) {return loop?loop->hz:0;}
uint64_t scr_practice_omitted_draw_commands(const scr_practice_loop *loop) {return loop?loop->omitted_draw_commands:0;}
int scr_practice_is_paused(const scr_practice_loop *loop) {return loop?loop->paused:0;}
scr_flow_action scr_practice_action(const scr_practice_loop *loop) {return loop?loop->action:SCR_FLOW_CONTINUE;}
unsigned scr_practice_missing_features(const scr_practice_loop *loop) {
    if(!loop)return 0;
    return SCR_LOOP_MISSING_NETWORK|SCR_LOOP_MISSING_LEGACY_SAVES;
}
scr_status scr_practice_advance(scr_practice_loop *loop,uint8_t elapsed,unsigned *steps) {
    scr_status status;
    unsigned i,count=0;
    uint8_t *g;
    if(steps)*steps=0;
    if(!loop)return SCR_BAD_ARGUMENT;
    g=loop->game;
    if(loop->action==SCR_FLOW_GAME_OVER || loop->action==SCR_FLOW_RETURN_TO_MENU)return SCR_OK;
    {
        int pressed=loop->input.keyboard[0x19]==0xb3u;
        if(pressed && !loop->pause_key_held) {
            loop->paused=!loop->paused;
            g[0xd4a4]=loop->paused?0x80u:0;g[0xd4b9]=loop->paused?0x80u:0;
            if(loop->paused) {
                g[0xd4f4]=0;g[0xd4f5]=0;scr_audio_stop(&loop->audio);
            } else {
                status=scr_audio_play(&loop->audio,7);if(status!=SCR_OK)return status;
                status=update_engine(loop);if(status!=SCR_OK)return status;
            }
        }
        loop->pause_key_held=pressed;
        if(loop->paused)return SCR_OK;
    }
    for(i=0;i<elapsed;++i){status=vblank(loop);if(status!=SCR_OK)return status;}
    g[0xd4a9]=elapsed;g[0xd117]=0;--g[0xd4ac];g[0xd442]=(uint8_t)(elapsed-1u);
    do {
        scr_controls_events controls;
        scr_dynamics_events events;
        status=scr_controls_poll(g,SCR_DATA_SIZE,&loop->input,loop->infinite_boost,&controls);
        if(status!=SCR_OK)return status;
        if(controls.redraw_fuel) {
            status=scr_hud_fuel(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE);if(status!=SCR_OK)return status;
        }
        status=scr_simulation_physics(&loop->simulation,&events);if(status!=SCR_OK)return status;
        status=sounds(loop,&events);if(status!=SCR_OK)return status;
        status=update_engine(loop);if(status!=SCR_OK)return status;
        status=prepare_frame(loop,1);if(status!=SCR_OK)return status;
        if(!g[0xd442]) {
            status=render(loop);if(status!=SCR_OK)return status;
            status=frame_tail(loop);if(status!=SCR_OK)return status;
        }
        ++count;--g[0xd442];
    }while(!(g[0xd442]&0x80u));
    {
        uint8_t *vertices=NULL;size_t capacity=0;
        if(g[0xe333]==5u){
            uint32_t offset=loop->visibility.segment_data[51];
            if(offset>sizeof(loop->visibility.segment_geometry)-84u)return SCR_BAD_TRACK;
            vertices=loop->visibility.segment_geometry+offset;capacity=sizeof(loop->visibility.segment_geometry)-offset;
        }
        status=scr_bridge_update(&loop->simulation.track,loop->simulation.physics.frame_multiplier,vertices,capacity,NULL);
        if(status!=SCR_OK)return status;
    }
    status=scr_hud_speedometer(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE);if(status!=SCR_OK)return status;
    {
        scr_race_events events;
        status=scr_race_damage_rendered(&loop->race,&events,damage_feedback,loop);if(status!=SCR_OK)return status;
        status=race_commands(loop,&events);if(status!=SCR_OK)return status;
        status=scr_race_frame(&loop->race,&events);if(status!=SCR_OK)return status;
        status=race_commands(loop,&events);if(status!=SCR_OK)return status;
    }
    {
        unsigned object;
        status=scr_hud_distance(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,&object);if(status!=SCR_OK)return status;
        if(object) {
            size_t parameters=0x5ba6cu+object*16u;
            status=scr_overlay_draw_masked(&loop->overlay,g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,
                object,r16(g,parameters+8u),r16(g,parameters+10u));if(status!=SCR_OK)return status;
        }
    }
    {
        scr_flow_result flow;
        status=scr_flow_after_display(g,SCR_DATA_SIZE,loop->input.keyboard[0x45]==0xb3u,&flow);
        if(status!=SCR_OK)return status;
        loop->action=flow.action;
        if(flow.action==SCR_FLOW_RESTART) {
            scr_dynamics_events events;
            scr_audio_stop(&loop->audio);
            status=scr_simulation_spawn(&loop->simulation,flow.restart_segment,&events);if(status!=SCR_OK)return status;
            reset_debris(g);
            status=sounds(loop,&events);if(status!=SCR_OK)return status;
            status=prepare_frame(loop,1);if(status!=SCR_OK)return status;
            status=scr_audio_play(&loop->audio,7);if(status!=SCR_OK)return status;
            status=update_engine(loop);if(status!=SCR_OK)return status;
            status=render(loop);if(status!=SCR_OK)return status;
            status=frame_tail(loop);if(status!=SCR_OK)return status;
        } else if(flow.action==SCR_FLOW_GAME_OVER || flow.action==SCR_FLOW_RETURN_TO_MENU) {
            if(flow.action==SCR_FLOW_GAME_OVER) {
                size_t parameters=0x5ba6cu+51u*16u;
                status=scr_overlay_draw_masked(&loop->overlay,g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE,
                    51,r16(g,parameters+8u),r16(g,parameters+10u));if(status!=SCR_OK)return status;
                g[0xd48e]=0x80;g[0x4ff5a]=4;g[0x4ff5b]=0x3c;
                status=scr_hud_message(g,SCR_DATA_SIZE,loop->planar,SCR_PLANAR_SIZE);if(status!=SCR_OK)return status;
                if(flow.existing_hole) {
                    status=scr_damage_hole(&loop->overlay,g,SCR_DATA_SIZE,loop->planar,NULL,SCR_PLANAR_SIZE,
                        SCR_DAMAGE_EXISTING_HOLE,flow.existing_hole);if(status!=SCR_OK)return status;
                }
            }
            scr_audio_stop(&loop->audio);
        }
    }
    status=scr_planar_rgb(loop->planar,SCR_PLANAR_SIZE,g+0x11a84,32,loop->rgb,SCR_RGB_SIZE);
    if(status!=SCR_OK)return status;
    status=scr_overlay_draw_wheel_sprites_rgb(&loop->overlay,g,SCR_DATA_SIZE,loop->rgb,SCR_RGB_SIZE,loop->wheel_sprites);
    if(status!=SCR_OK)return status;
    if(steps)*steps=count;
    return SCR_OK;
}
