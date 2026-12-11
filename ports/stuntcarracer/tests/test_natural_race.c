/* End-to-end local race through the public session API. The original AI
 * reaches the source lap target naturally. No trainer, forced outcome, game
 * byte writes, direct-track bypass, driving input or substituted leaf calls.
 * Supply the privately decoded 408540-byte original game-data file.
 */
#include "scr_session.h"
#include <stdio.h>
#include <stdlib.h>

#ifdef __AROS__
#include <exec/types.h>
ULONG __stack=131072;
#endif

#define CHECK(x) do{if(!(x)){fprintf(stderr,"natural race:%d %s\n",__LINE__,#x);goto failure;}}while(0)
static unsigned word(const uint8_t *game,size_t offset) {
    return ((unsigned)game[offset]<<8)|game[offset+1u];
}
/* No audio device is opened by this headless test, so it can commit a menu
 * transition immediately without retaining an outgoing loop's mixer pointer.
 */
static int key(scr_session *session,uint8_t rawkey) {
    if(scr_session_rawkey(session,rawkey,0)!=SCR_OK)return 0;
    if(scr_session_transition_pending(session)&&scr_session_commit(session)!=SCR_OK)return 0;
    if(scr_session_rawkey(session,(uint8_t)(rawkey|0x80u),0)!=SCR_OK)return 0;
    return !scr_session_transition_pending(session)||scr_session_commit(session)==SCR_OK;
}
int main(int argc,char **argv) {
    uint8_t *data=NULL;
    FILE *file=NULL;
    scr_session *session=NULL;
    scr_status status;
    unsigned tick=0,steps=0,total_steps=0,previous_lap=0;
    int result=20;
    if(argc!=2){fputs("Usage: scr-natural-race game-data-native.bin\n",stderr);return 20;}
    data=malloc(SCR_DATA_SIZE);CHECK(data);
    file=fopen(argv[1],"rb");CHECK(file);
    {
        int valid=fread(data,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE&&fgetc(file)==EOF&&!ferror(file);
        int closed=fclose(file);file=NULL;CHECK(valid&&closed==0);
    }
    session=scr_session_create(data,SCR_DATA_SIZE,0,-1,&status);
    CHECK(session&&status==SCR_OK);
    CHECK(scr_session_current_menu(session)==SCR_MENU_GAME_MODE);CHECK(key(session,0x44));
    CHECK(scr_session_current_menu(session)==SCR_MENU_NAME);CHECK(key(session,0x44));
    CHECK(scr_session_current_menu(session)==SCR_MENU_MAIN);
    CHECK(key(session,3));CHECK(key(session,0x44));
    CHECK(scr_session_current_phase(session)==SCR_SESSION_MATCHUP);CHECK(key(session,0x44));
    CHECK(scr_session_current_phase(session)==SCR_SESSION_PREVIEW);CHECK(key(session,0x44));
    CHECK(scr_session_current_phase(session)==SCR_SESSION_DRIVING&&scr_session_is_competitive(session));
    for(tick=0;tick<30000u&&scr_session_current_phase(session)==SCR_SESSION_DRIVING;++tick){
        const uint8_t *game=scr_practice_state(scr_session_gameplay(session));
        CHECK(scr_practice_input(scr_session_gameplay(session))->joystick_active_low==0xffu);
        if(tick%1000u==0||game[0xd421]!=previous_lap){
            printf("NATURAL_RACE tick=%u track=%u timer=%u start=%u opponent=%u laps=%u segment=%u progress=%04x speed=%u player_laps=%u outcome=%02x blink=%u\n",
                tick,game[0xe333],game[0xd4df],game[0xd4c4],game[0xe329],game[0xd421],game[0xd41d],
                word(game,0xd40c),word(game,0xd4ee),game[0xd420],game[0xd4b4],game[0xd46c]);
            fflush(stdout);previous_lap=game[0xd421];
        }
        status=scr_session_advance(session,1,&steps);CHECK(status==SCR_OK);
        CHECK(!scr_session_transition_pending(session));total_steps+=steps;
    }
    CHECK(scr_session_current_phase(session)==SCR_SESSION_FINISH);
    {
        const uint8_t *game=scr_practice_state(scr_session_gameplay(session));
        printf("NATURAL_RACE_FINISH ticks=%u steps=%u player=%u opponent=%u player_laps=%u opponent_laps=%u max_laps=%u outcome=%02x\n",
            tick,total_steps,game[0x50479],game[0xe329],game[0xd420],game[0xd421],game[0xd499],game[0xd4b4]);
        CHECK(game[0xd421]==game[0xd499]&&game[0xd499]==4u);
        CHECK(game[0xd420]<game[0xd499]&&(game[0xd4b4]&0x80u)!=0);
    }
    /* Confirm the real finish panel through its normal Space action. */
    CHECK(key(session,0x40));CHECK(scr_session_current_phase(session)==SCR_SESSION_RESULTS);
    puts("PASS full natural AI race: original menus, countdown, AI laps, finish and results; no trainer, no driving input, no state mutation");
    result=0;
failure:
    if(file)(void)fclose(file);
    scr_session_destroy(session);free(data);return result;
}
