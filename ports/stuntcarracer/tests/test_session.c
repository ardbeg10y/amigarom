#include "scr_session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"session:%d %s\n",__LINE__,#x);exit(1);}}while(0)
static void key(scr_session *s,uint8_t raw){
    CHECK(scr_session_rawkey(s,raw,0)==SCR_OK);
    if(scr_session_transition_pending(s))CHECK(scr_session_commit(s)==SCR_OK);
    CHECK(scr_session_rawkey(s,(uint8_t)(raw|0x80u),0)==SCR_OK);
    if(scr_session_transition_pending(s))CHECK(scr_session_commit(s)==SCR_OK);
}
static void storage_checks(scr_session *s,const char *path){
    uint8_t expected[SCR_SAVE_BYTES],actual[SCR_SAVE_BYTES];FILE *file;
    char backup[600];
    CHECK(strlen(path)<512u);CHECK(scr_session_storage_path(s,path)==SCR_OK);
    file=fopen(path,"rb");CHECK(file==NULL); /* Test path must be unused. */
    key(s,4);key(s,0x44);CHECK(scr_session_current_menu(s)==SCR_MENU_STORAGE);
    key(s,2);key(s,0x44);
    CHECK(scr_session_export(s,expected,sizeof(expected))==SCR_OK);
    file=fopen(path,"rb");CHECK(file);CHECK(fread(actual,1,sizeof(actual),file)==sizeof(actual)&&fgetc(file)==EOF);CHECK(fclose(file)==0);
    CHECK(!memcmp(expected,actual,sizeof(actual)));
    /* A second save replaces only the test's own file using backup/commit. */
    key(s,2);key(s,0x44);
    (void)snprintf(backup,sizeof(backup),"%s.bak",path);
    file=fopen(backup,"rb");CHECK(file==NULL);
    file=fopen(backup,"wb");CHECK(file);CHECK(fputc(0x5a,file)==0x5a&&fclose(file)==0);
    key(s,2);key(s,0x44); /* Recovery backup must block replacement. */
    file=fopen(path,"rb");CHECK(file);CHECK(fread(actual,1,sizeof(actual),file)==sizeof(actual)&&fclose(file)==0);
    CHECK(!memcmp(actual,expected,sizeof(actual)));CHECK(remove(backup)==0);
    actual[0]^=1;file=fopen(path,"wb");CHECK(file);CHECK(fwrite(actual,1,sizeof(actual),file)==sizeof(actual)&&fclose(file)==0);
    key(s,1);key(s,0x44); /* Invalid native file must leave career untouched. */
    CHECK(scr_session_export(s,actual,sizeof(actual))==SCR_OK);
    CHECK(!memcmp(actual,expected,sizeof(actual)));
    file=fopen(path,"wb");CHECK(file);CHECK(fwrite(expected,1,sizeof(expected),file)==sizeof(expected)&&fclose(file)==0);
    key(s,1);key(s,0x44);CHECK(scr_session_current_menu(s)==SCR_MENU_MAIN);
    CHECK(remove(path)==0);puts("Native file save/replace/backup protection/corrupt load checks passed");
}
static void real_data(const char *path,const char *storage_path){
    uint8_t *game=malloc(SCR_DATA_SIZE),*snapshot=malloc(SCR_DATA_SIZE),save[SCR_SAVE_BYTES];
    FILE *file=fopen(path,"rb");scr_session *s;scr_status status;unsigned steps,i,races=0,rounds=0;
    CHECK(game&&snapshot&&file);CHECK(fread(game,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE&&fgetc(file)==EOF);CHECK(fclose(file)==0);
    s=scr_session_create(game,SCR_DATA_SIZE,0,-1,&status);CHECK(s&&status==SCR_OK);
    CHECK(scr_session_current_menu(s)==SCR_MENU_GAME_MODE);key(s,0x44);
    CHECK(scr_session_current_menu(s)==SCR_MENU_NAME);key(s,0x44);
    CHECK(scr_session_current_menu(s)==SCR_MENU_MAIN);
    CHECK(scr_session_export(s,save,sizeof(save))==SCR_OK);
    /* Default main selection is either practice or season depending on the
     * last mode; explicit digit3 (raw3) selects source main index2. */
    key(s,3);key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_MATCHUP);
    key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_PREVIEW);
    key(s,0x4e);key(s,0x4f); /* The source's two preview rotation controls. */
    key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_DRIVING);
    CHECK(scr_session_is_competitive(s));
    scr_input_set_joystick(scr_practice_input(scr_session_gameplay(s)),SCR_INPUT_UP|SCR_INPUT_FIRE);
    for(i=0;i<1200u;++i){
        const uint8_t *state;
        status=scr_session_advance(s,1,&steps);
        if(status!=SCR_OK)fprintf(stderr,"competitive frame %u: %s\n",i,scr_status_string(status));
        CHECK(status==SCR_OK);CHECK(!scr_session_transition_pending(s));
        state=scr_practice_state(scr_session_gameplay(s));
        if((state[0xd4c4]&0x80u) && state[0xd444] &&
           (state[0xd40c]!=4u || state[0xd40d] || state[0xd41d]!=state[0xe31b]))break;
    }
    CHECK(i<1200u);puts("Original AI moved after the real race-start countdown");
    CHECK(scr_practice_state(scr_session_gameplay(s))[0xd41d]<100u);
    /* Test loss/abort path as a real user leaves a competitive race. */
    key(s,0x45);CHECK(scr_session_current_phase(s)==SCR_SESSION_RESULTS);
    CHECK(scr_session_export(s,save,sizeof(save))==SCR_BAD_ARGUMENT);
    key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_STANDINGS);
    key(s,0x44);++races;
    while(scr_session_current_phase(s)!=SCR_SESSION_PROMOTION&&scr_session_current_phase(s)!=SCR_SESSION_MENU){
        CHECK(++rounds<12u);
        CHECK(scr_session_current_phase(s)==SCR_SESSION_MATCHUP);
        key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_PREVIEW);
        key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_DRIVING);
        /* Trainer is an existing explicit input action, then native race jobs
         * consume it. No replacement success branch is added for this test. */
        scr_practice_trainer_action(scr_session_gameplay(s),SCR_KEY_WIN_RACE);
        for(i=0;i<2000u&&scr_session_current_phase(s)==SCR_SESSION_DRIVING;++i){
            status=scr_session_advance(s,1,&steps);
            if(status!=SCR_OK)fprintf(stderr,"trainer race %u frame %u: %s\n",races,i,scr_status_string(status));
            CHECK(status==SCR_OK);
        }
        CHECK(scr_session_current_phase(s)==SCR_SESSION_FINISH);
        key(s,0x40);CHECK(scr_session_current_phase(s)==SCR_SESSION_RESULTS);
        key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_STANDINGS);
        key(s,0x44);++races;
    }
    CHECK(races==4u);
    if(scr_session_current_phase(s)==SCR_SESSION_PROMOTION)key(s,0x44);
    CHECK(scr_session_current_phase(s)==SCR_SESSION_MENU);
    /* Replay restores the original pre-season division/standings, including
     * after promotion, rather than merely clearing the new division's scores.
     */
    key(s,4);key(s,0x44);CHECK(scr_session_current_menu(s)==SCR_MENU_STORAGE);
    key(s,3);key(s,0x44);CHECK(scr_session_current_phase(s)==SCR_SESSION_MENU);
    CHECK(!memcmp(save+16,scr_session_state(s)+0xe2b6,27));
    CHECK(scr_session_import(s,save,sizeof(save))==SCR_OK);
    CHECK(scr_session_state(s)[0xe2ce]==0);
    memcpy(snapshot,scr_session_state(s),SCR_DATA_SIZE);save[34]^=1;
    CHECK(scr_session_import(s,save,sizeof(save))!=SCR_OK);
    CHECK(!memcmp(snapshot,scr_session_state(s),SCR_DATA_SIZE));
    if(storage_path)storage_checks(s,storage_path);
    key(s,0x59);CHECK(scr_session_current_phase(s)==SCR_SESSION_QUIT);
    scr_session_destroy(s);
    s=scr_session_create(game,SCR_DATA_SIZE,1,5,&status);CHECK(s&&status==SCR_OK);
    CHECK(scr_session_current_phase(s)==SCR_SESSION_DRIVING&&!scr_session_is_competitive(s));
    memcpy(snapshot,scr_session_state(s)+0xe2b6,27);
    key(s,0x45);CHECK(scr_session_current_phase(s)==SCR_SESSION_MENU);
    CHECK(!memcmp(snapshot,scr_session_state(s)+0xe2b6,27));scr_session_destroy(s);
    free(snapshot);free(game);puts("Local career/menu/race/result/season progression and storage passed");
}
int main(int argc,char **argv){
    scr_status status=SCR_OK;CHECK(!scr_session_create(NULL,SCR_DATA_SIZE,0,-1,&status)&&status==SCR_BAD_ARGUMENT);
    CHECK(scr_session_commit(NULL)==SCR_BAD_ARGUMENT);
    if(argc==2||argc==3)real_data(argv[1],argc==3?argv[2]:NULL);else CHECK(argc==1);
    return 0;
}
