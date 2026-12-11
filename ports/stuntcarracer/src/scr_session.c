/* Native nonblocking composition of the original local menu/season/race flow.
 * Original algorithms live in menu/league/opponent/race modules; fades, host
 * file IO and deferred device ownership are explicit native policies.
 */
#include "scr_session.h"
#include "scr_league.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

enum {PENDING_NONE,PENDING_MENU_ACTION,PENDING_FINISH,PENDING_ABORT,PENDING_MAIN,PENDING_QUIT};
struct scr_session {
    uint8_t *game,*assets;
    scr_menu *menu;
    scr_practice_loop *loop;
    scr_records records;
    uint8_t checkpoint[SCR_LEAGUE_STATE_BYTES];
    scr_league_pair pair;
    scr_menu_action action;
    scr_session_phase phase;
    int ntsc,competitive,season_active,season_complete,pending;
    int fire_held,return_held,finish_ready;
    int checkpoint_valid;
    char path[512];
};
#define TRY(call) do{scr_status value=(call);if(value!=SCR_OK)return value;}while(0)
static scr_status show(scr_session *s,scr_menu_page page,scr_session_phase phase) {
    s->phase=phase;
    TRY(scr_menu_set_records(s->menu,s->records.lap,256,s->records.race,256));
    return scr_menu_show(s->menu,page);
}
static scr_status start_driving(scr_session *s,unsigned track,int competitive) {
    scr_status status;
    if(track>=8u || s->loop)return SCR_BAD_ARGUMENT;
    s->competitive=competitive;
    TRY(scr_records_transfer(&s->records,s->game,SCR_DATA_SIZE,1));
    s->loop=scr_practice_create_game(s->game,s->assets,SCR_DATA_SIZE,track,s->ntsc,competitive,&status);
    if(!s->loop)return status;
    /* Practice owns a deliberately isolated state. Import global track record
     * fields after its historical reset, without disturbing career tables.
     */
    if(!competitive){
        uint8_t *game=(uint8_t *)scr_practice_state(s->loop);
        TRY(scr_records_transfer(&s->records,game,SCR_DATA_SIZE,1));
    }
    s->phase=SCR_SESSION_DRIVING;s->finish_ready=0;return SCR_OK;
}
static scr_status next_race(scr_session *s) {
    unsigned attempts;
    for(attempts=0;attempts<6u;++attempts){
        TRY(scr_league_next_pairing(s->game,SCR_DATA_SIZE,&s->pair));
        if(s->pair.human_race){
            s->game[0xe322]=0x80;s->competitive=1;
            return show(s,SCR_MENU_MATCHUP,SCR_SESSION_MATCHUP);
        }
        TRY(scr_league_resolve_round(s->game,SCR_DATA_SIZE,0));
        TRY(scr_league_advance_round(s->game,SCR_DATA_SIZE,&s->season_complete));
        if(s->season_complete)return show(s,SCR_MENU_STANDINGS,SCR_SESSION_STANDINGS);
    }
    return SCR_BAD_ARGUMENT;
}
static scr_status finish_race(scr_session *s,int aborting) {
    const uint8_t *game;
    if(!s->loop)return SCR_BAD_ARGUMENT;
    game=scr_practice_state(s->loop);
    if(s->competitive){
        memcpy(s->game,game,SCR_DATA_SIZE);
        if(aborting)s->game[0xd4b4]=0xc0;
        /* Original runMainGame tail saves the shared RNG for the next race. */
        memcpy(s->game+0x54fb8,s->game+0x53ea2,5);
        TRY(scr_records_transfer(&s->records,s->game,SCR_DATA_SIZE,0));
        TRY(scr_league_resolve_round(s->game,SCR_DATA_SIZE,s->game[0xd4b4]));
    }
    /* The original practice return bypasses transferLapRecords. Preserve the
     * caller's career and saved record tables when leaving isolated practice.
     */
    scr_practice_destroy(s->loop);s->loop=NULL;
    return show(s,s->competitive?SCR_MENU_RESULTS:SCR_MENU_MAIN,
        s->competitive?SCR_SESSION_RESULTS:SCR_SESSION_MENU);
}
static scr_status continue_page(scr_session *s) {
    switch(s->phase){
    case SCR_SESSION_MATCHUP:return show(s,SCR_MENU_PREVIEW,SCR_SESSION_PREVIEW);
    case SCR_SESSION_PREVIEW:return start_driving(s,s->game[0xe333],s->competitive);
    case SCR_SESSION_RESULTS:return show(s,SCR_MENU_STANDINGS,SCR_SESSION_STANDINGS);
    case SCR_SESSION_STANDINGS:
        if(!s->season_complete)TRY(scr_league_advance_round(s->game,SCR_DATA_SIZE,&s->season_complete));
        if(s->season_complete){
            scr_league_season result;
            TRY(scr_league_finish_season(s->game,SCR_DATA_SIZE,&result));
            s->season_active=0;
            if(s->game[0x4acf6]&0x80u)return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
            return show(s,SCR_MENU_PROMOTION,SCR_SESSION_PROMOTION);
        }
        return next_race(s);
    case SCR_SESSION_PROMOTION:return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
    default:return SCR_OK;
    }
}
scr_status scr_session_export(const scr_session *s,uint8_t *output,size_t capacity) {
    if(!s || s->loop || s->pending || (s->phase!=SCR_SESSION_MENU&&s->phase!=SCR_SESSION_MATCHUP))return SCR_BAD_ARGUMENT;
    return scr_save_encode(s->game,SCR_DATA_SIZE,&s->records,s->season_active,
        s->checkpoint,s->checkpoint_valid,output,capacity);
}
scr_status scr_session_import(scr_session *s,const uint8_t *input,size_t length) {
    scr_status status;
    if(!s || s->loop)return SCR_BAD_ARGUMENT;
    status=scr_save_decode(s->game,SCR_DATA_SIZE,&s->records,&s->season_active,
        s->checkpoint,&s->checkpoint_valid,input,length);
    if(status!=SCR_OK)return status;
    s->season_complete=0;s->competitive=0;
    return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
}
static int exists(const char *path) {
    FILE *file=fopen(path,"rb");
    if(file){(void)fclose(file);return 1;}
    return errno!=ENOENT;
}
static scr_status storage(scr_session *s,int load) {
    uint8_t bytes[SCR_SAVE_BYTES];FILE *file;int ok=0,backed_up=0;
    char temporary[sizeof(s->path)+5u],backup[sizeof(s->path)+5u];
    scr_status status=SCR_BAD_ARGUMENT;
    if(load){
        file=fopen(s->path,"rb");
        if(file){
            ok=fread(bytes,1,sizeof(bytes),file)==sizeof(bytes)&&fgetc(file)==EOF&&!ferror(file);
            if(fclose(file)!=0)ok=0;
            if(ok)status=scr_session_import(s,bytes,sizeof(bytes));
        }
        return scr_menu_set_notice(s->menu,status==SCR_OK?"Career loaded":"Cannot load career: missing or invalid file");
    }
    status=scr_session_export(s,bytes,sizeof(bytes));
    if(status==SCR_OK){
        (void)snprintf(temporary,sizeof(temporary),"%s.new",s->path);
        (void)snprintf(backup,sizeof(backup),"%s.bak",s->path);
        /* AROS stdc rename deletes an existing destination before attempting
         * Rename. Never use it to replace the only surviving career file.
         * Retain recoverable .new/.bak files if a commit/rollback fails.
         */
        if(exists(temporary)||exists(backup))
            return scr_menu_set_notice(s->menu,"Save backup exists: check .new/.bak files");
        file=fopen(temporary,"wb");
        if(file){
            ok=fwrite(bytes,1,sizeof(bytes),file)==sizeof(bytes);
            if(fclose(file)!=0)ok=0;
            if(ok&&exists(s->path)){
                if(rename(s->path,backup)==0)backed_up=1;
                else ok=0;
            }
            if(ok&&rename(temporary,s->path)==0){
                status=SCR_OK;if(backed_up)(void)remove(backup);
            }else{
                status=SCR_BAD_ARGUMENT;
                if(backed_up&&!exists(s->path))(void)rename(backup,s->path);
            }
        }else status=SCR_BAD_ARGUMENT;
    }
    return scr_menu_set_notice(s->menu,status==SCR_OK?"Career saved":"Cannot save career: check file location");
}
static scr_status menu_action(scr_session *s) {
    switch(s->action.kind){
    case SCR_MENU_ACTION_NONE:return SCR_OK;
    case SCR_MENU_ACTION_SINGLE_PLAYER:return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
    case SCR_MENU_ACTION_PRACTICE:
        s->game[0xe333]=(uint8_t)s->action.track_index;
        s->competitive=0;
        return show(s,SCR_MENU_PREVIEW,SCR_SESSION_PREVIEW);
    case SCR_MENU_ACTION_START_SEASON:
        if(!s->season_active){
            TRY(scr_league_export_state(s->game,SCR_DATA_SIZE,s->checkpoint,sizeof(s->checkpoint)));
            s->checkpoint_valid=1;
            TRY(scr_league_begin_season(s->game,SCR_DATA_SIZE));s->season_active=1;s->season_complete=0;
        }
        return next_race(s);
    case SCR_MENU_ACTION_CONTINUE:return continue_page(s);
    case SCR_MENU_ACTION_CANCEL:return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
    case SCR_MENU_ACTION_LOAD:return storage(s,1);
    case SCR_MENU_ACTION_SAVE:return storage(s,0);
    case SCR_MENU_ACTION_REPLAY:
        if(!s->checkpoint_valid)return scr_menu_set_notice(s->menu,"No season available to replay");
        TRY(scr_league_import_state(s->game,SCR_DATA_SIZE,s->checkpoint,sizeof(s->checkpoint)));
        s->season_active=0;TRY(scr_league_initialize_tables(s->game,SCR_DATA_SIZE));
        return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
    case SCR_MENU_ACTION_MULTIPLAYER:case SCR_MENU_ACTION_COMPUTER_LINK:
        return scr_menu_set_notice(s->menu,"Choose TCP Host or Join at startup");
    case SCR_MENU_ACTION_EXIT:s->phase=SCR_SESSION_QUIT;return SCR_OK;
    }
    return SCR_BAD_ARGUMENT;
}
scr_session *scr_session_create(const uint8_t *game,size_t size,int ntsc,int track,scr_status *out) {
    scr_session *s=NULL;scr_status status=SCR_BAD_ARGUMENT;
    if(out)*out=status;
    if(!game || size!=SCR_DATA_SIZE || track< -1 || track>=8)return NULL;
    s=calloc(1,sizeof(*s));if(!s){status=SCR_NO_MEMORY;goto fail;}
    s->game=malloc(size);s->assets=malloc(size);
    if(!s->game||!s->assets){status=SCR_NO_MEMORY;goto fail;}
    memcpy(s->assets,game,size);
    memcpy(s->game,game,size);memset(s->game+0xd3f8,0,0xe2cfu-0xd3f8u);
    s->game[0x4953c]=0;s->ntsc=ntsc!=0;
    status=scr_league_new_career(s->game,size);if(status!=SCR_OK)goto fail;
    status=scr_league_begin_season(s->game,size);if(status!=SCR_OK)goto fail;
    status=scr_league_export_state(s->game,size,s->checkpoint,sizeof(s->checkpoint));if(status!=SCR_OK)goto fail;
    s->checkpoint_valid=1;
    s->game[0xe333]=0;
    status=scr_records_init(&s->records,s->game,size);if(status!=SCR_OK)goto fail;
    s->menu=scr_menu_create(s->game,size,SCR_MENU_GAME_MODE,&status);if(!s->menu)goto fail;
    status=scr_menu_set_records(s->menu,s->records.lap,256,s->records.race,256);if(status!=SCR_OK)goto fail;
    memcpy(s->path,"StuntCarRacer.sav",17);
    if(track>=0){s->game[0xe333]=(uint8_t)track;status=start_driving(s,(unsigned)track,0);if(status!=SCR_OK)goto fail;}
    if(out)*out=SCR_OK;
    return s;
fail:scr_session_destroy(s);if(out)*out=status;return NULL;
}
void scr_session_destroy(scr_session *s){if(s){scr_practice_destroy(s->loop);scr_menu_destroy(s->menu);free(s->assets);free(s->game);free(s);}}
scr_session_phase scr_session_current_phase(const scr_session *s){return s?s->phase:SCR_SESSION_QUIT;}
scr_menu_page scr_session_current_menu(const scr_session *s){return s?scr_menu_current_page(s->menu):SCR_MENU_MAIN;}
scr_practice_loop *scr_session_gameplay(scr_session *s){return s?s->loop:NULL;}
const uint8_t *scr_session_state(const scr_session *s){return s?s->game:NULL;}
const scr_records *scr_session_records(const scr_session *s){return s?&s->records:NULL;}
int scr_session_is_competitive(const scr_session *s){return s?s->competitive:0;}
int scr_session_transition_pending(const scr_session *s){return s?s->pending!=PENDING_NONE:0;}
scr_status scr_session_storage_path(scr_session *s,const char *path){
    size_t length;if(!s||!path)return SCR_BAD_ARGUMENT;
    length=strlen(path);if(!length||length>=sizeof(s->path))return SCR_BAD_SIZE;
    memcpy(s->path,path,length+1u);return SCR_OK;
}
scr_status scr_session_rawkey(scr_session *s,uint8_t raw,uint8_t ascii){
    unsigned key=raw&0x7fu;int release=(raw&0x80u)!=0;
    if(!s)return SCR_BAD_ARGUMENT;
    if(key==0x40u)s->fire_held=!release;
    if(key==0x44u)s->return_held=!release;
    if(s->pending)return SCR_OK;
    if(key==0x59u && !release){s->pending=PENDING_QUIT;return SCR_OK;}
    if(s->phase==SCR_SESSION_DRIVING){
        if(key==0x45u&&!release)s->pending=PENDING_ABORT;
        return SCR_OK;
    }
    if(s->phase==SCR_SESSION_FINISH){
        if(!s->fire_held&&!s->return_held)s->finish_ready=1;
        if(!release&&s->finish_ready&&(key==0x40u||key==0x44u))s->pending=PENDING_FINISH;
        if(key==0x45u&&!release)s->pending=PENDING_FINISH;
        return SCR_OK;
    }
    if(s->phase==SCR_SESSION_MATCHUP&&key==0x45u&&!release){s->pending=PENDING_MAIN;return SCR_OK;}
    TRY(scr_menu_rawkey(s->menu,raw,ascii,&s->action));
    if(s->action.kind!=SCR_MENU_ACTION_NONE)s->pending=PENDING_MENU_ACTION;
    return SCR_OK;
}
scr_status scr_session_advance(scr_session *s,uint8_t elapsed,unsigned *steps){
    scr_flow_action action;
    if(steps)*steps=0;
    if(!s)return SCR_BAD_ARGUMENT;
    if(s->phase!=SCR_SESSION_DRIVING||s->pending)return SCR_OK;
    TRY(scr_practice_advance(s->loop,elapsed,steps));action=scr_practice_action(s->loop);
    if(action==SCR_FLOW_GAME_OVER){s->phase=SCR_SESSION_FINISH;s->finish_ready=!s->fire_held&&!s->return_held;}
    else if(action==SCR_FLOW_RETURN_TO_MENU)s->pending=PENDING_ABORT;
    return SCR_OK;
}
scr_status scr_session_commit(scr_session *s){
    int pending;if(!s)return SCR_BAD_ARGUMENT;pending=s->pending;s->pending=PENDING_NONE;
    switch(pending){
    case PENDING_NONE:return SCR_OK;
    case PENDING_MENU_ACTION:return menu_action(s);
    case PENDING_FINISH:return finish_race(s,0);
    case PENDING_ABORT:return finish_race(s,1);
    case PENDING_MAIN:return show(s,SCR_MENU_MAIN,SCR_SESSION_MENU);
    case PENDING_QUIT:s->phase=SCR_SESSION_QUIT;return SCR_OK;
    }
    return SCR_BAD_ARGUMENT;
}
scr_status scr_session_render(scr_session *s,const uint8_t **rgb){
    if(rgb)*rgb=NULL;
    if(!s||!rgb)return SCR_BAD_ARGUMENT;
    if(s->loop)return scr_practice_render(s->loop,rgb);
    *rgb=scr_menu_rgb(s->menu);return *rgb?SCR_OK:SCR_BAD_ARGUMENT;
}
#undef TRY
